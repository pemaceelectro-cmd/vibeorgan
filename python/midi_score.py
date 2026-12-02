"""MIDI score, tick/second conversion and project validation."""
from bisect import bisect_right
from collections import defaultdict, deque
import copy

import mido

from organ_model import Organ


DEFAULT_TEMPO = 500_000  # Microseconds per beat.
SCORE_FIELDS = {
    'ppq', 'tracks', 'notes', 'other', 'automation', 'tempo_map', 'meter_map', 'end_tick',
}


class MidiScore:
    """Editable score in ticks, with derived time indices.

    Notes contain track, channel, pitch, start tick, end tick and velocity.
    Track and channel indices start at zero. Call rebuild() after editing
    to refresh the render timeline in seconds.
    """

    def __init__(self, path):
        self.path = str(path)
        midi_file = mido.MidiFile(path)
        if midi_file.type == 2 or midi_file.ticks_per_beat <= 0:
            raise ValueError('MIDI type 2 and SMPTE time division are not supported')

        self.ppq = midi_file.ticks_per_beat
        self.tracks = []
        self.notes = []
        self.other = []
        self.automation = {}
        self.tempo_map = {0: DEFAULT_TEMPO}
        self.meter_map = {0: '4/4'}
        self.end_tick = 0

        for track_index, track in enumerate(midi_file.tracks):
            self.tracks.append(track.name or f'Track {track_index + 1}')
            self._read_track(track_index, track)
        self.rebuild()

    def _read_track(self, track_index, track):
        tick = 0
        pending = defaultdict(deque)
        for message in track:
            tick += message.time
            if message.type == 'set_tempo':
                self.tempo_map[tick] = message.tempo
            elif message.type == 'time_signature':
                self.meter_map[tick] = f'{message.numerator}/{message.denominator}'
            elif message.type == 'note_on' and message.velocity:
                pending[message.channel, message.note].append((tick, message.velocity))
            elif message.type in ('note_off', 'note_on'):
                # Pair releases with the oldest attack for overlapping notes.
                attacks = pending[message.channel, message.note]
                if attacks:
                    start_tick, velocity = attacks.popleft()
                    self.notes.append([
                        track_index, message.channel, message.note,
                        start_tick, max(start_tick + 1, tick), velocity,
                    ])
            elif message.type not in ('end_of_track', 'track_name'):
                self.other.append([track_index, tick, message.dict()])

        # Close notes that never received a release at the end of the track.
        for (channel, pitch), attacks in pending.items():
            for start_tick, velocity in attacks:
                self.notes.append([
                    track_index, channel, pitch, start_tick, max(start_tick + 1, tick), velocity,
                ])
        self.end_tick = max(self.end_tick, tick)

    def _build_tempo_index(self):
        if type(self.ppq) is not int or self.ppq <= 0:
            raise ValueError('Invalid PPQ')
        for tick, tempo in self.tempo_map.items():
            if type(tick) is not int or tick < 0 or type(tempo) is not int or not 1 <= tempo <= 0xFFFFFF:
                raise ValueError('Invalid tempo map')

        self.tempo_map.setdefault(0, DEFAULT_TEMPO)
        self._ticks = []
        self._seconds = []
        self._tempos = []
        previous_tick = 0
        elapsed_seconds = 0.0
        previous_tempo = DEFAULT_TEMPO
        for tick, tempo in sorted(self.tempo_map.items()):
            elapsed_seconds += mido.tick2second(tick - previous_tick, self.ppq, previous_tempo)
            self._ticks.append(tick)
            self._seconds.append(elapsed_seconds)
            self._tempos.append(tempo)
            previous_tick = tick
            previous_tempo = tempo

    def seconds(self, tick):
        segment = max(0, bisect_right(self._ticks, tick) - 1)
        ticks_in_segment = tick - self._ticks[segment]
        return self._seconds[segment] + mido.tick2second(
            ticks_in_segment, self.ppq, self._tempos[segment],
        )

    def rebuild(self):
        """Validate data and rebuild the render timeline."""
        self._build_tempo_index()
        self.routes = {}
        pitches_by_route = defaultdict(list)
        timeline = []

        # At equal ticks: automation, releases/controllers, then attacks.
        for note_id, (track, channel, pitch, start_tick, end_tick, velocity) in enumerate(self.notes):
            values = (track, channel, pitch, start_tick, end_tick, velocity)
            if not (
                all(type(value) is int for value in values)
                and 0 <= track < len(self.tracks)
                and 0 <= channel < 16
                and 0 <= pitch < 128
                and 0 <= start_tick < end_tick
                and 1 <= velocity <= 127
            ):
                raise ValueError('Invalid note')
            pitches_by_route[track, channel].append(pitch)
            attack = mido.Message('note_on', channel=channel, note=pitch, velocity=velocity)
            release = mido.Message('note_off', channel=channel, note=pitch)
            timeline.append((start_tick, 2, track, attack, note_id))
            timeline.append((end_tick, 1, track, release, note_id))

        for track, tick, message in self.other:
            if message['type'] == 'control_change':
                timeline.append((tick, 1, track, mido.Message.from_dict(message), None))
        for tick, state in self.automation.items():
            timeline.append((tick, 0, -1, state, None))

        timeline.sort(key=lambda event: event[:3])
        self.render_events = [
            (self.seconds(tick), track, message, note_id)
            for tick, _, track, message, note_id in timeline
        ]
        self.events = [event[:3] for event in self.render_events]
        self.routes = {
            route: (len(pitches), min(pitches), max(pitches))
            for route, pitches in pitches_by_route.items()
        }
        self.tempos = [
            (tick, self.seconds(tick), mido.tempo2bpm(tempo))
            for tick, tempo in sorted(self.tempo_map.items())
        ]
        self.meters = [
            (tick, self.seconds(tick), meter) for tick, meter in sorted(self.meter_map.items())
        ]
        last_tick = max([
            self.end_tick,
            *(note[4] for note in self.notes),
            *self.automation,
            *self.tempo_map,
            *self.meter_map,
            *(tick for _, tick, _ in self.other),
        ])
        self.duration = self.seconds(last_tick)

    def encode(self):
        return dict(
            ppq=self.ppq,
            tracks=self.tracks,
            notes=self.notes,
            other=self.other,
            automation=self.automation,
            tempo_map=self.tempo_map,
            meter_map=self.meter_map,
            end_tick=self.end_tick,
        )

    @classmethod
    def decode(cls, d):
        if not isinstance(d, dict) or set(d) != SCORE_FIELDS:
            raise ValueError('Invalid score schema')
        score = cls.__new__(cls)
        score.path = 'Project'
        score.__dict__.update(copy.deepcopy(d))
        for field in ('automation', 'tempo_map', 'meter_map'):
            values = getattr(score, field)
            setattr(score, field, {int(tick): value for tick, value in values.items()})
        if (
            type(score.end_tick) is not int
            or score.end_tick < 0
            or not isinstance(score.tracks, list)
            or not all(isinstance(track, str) for track in score.tracks)
        ):
            raise ValueError('Invalid score metadata')
        score.rebuild()
        return score


def save_project(path, score, organ, routes, settings):
    from json_io import write_json_atomic

    validate_routing(score, organ, routes)
    project = dict(
        format='organ-midi',
        version=2,
        score=score.encode(),
        organ=organ.encode(),
        routes=[[track, channel, division] for (track, channel), division in routes.items()],
        settings=settings,
    )
    write_json_atomic(path, project)


def load_project(path):
    from json_io import read_json

    project = read_json(path)
    if project.get('format') != 'organ-midi' or project.get('version') != 2:
        raise ValueError('Unsupported MIDI project')
    score = MidiScore.decode(project['score'])
    organ = Organ.decode(project['organ'])
    routes = {(track, channel): division for track, channel, division in project['routes']}
    validate_routing(score, organ, routes)
    return score, organ, routes, project['settings']


def validate_routing(score, organ, routes):
    for (track, channel), division in routes.items():
        if not (
            type(track) is int and type(channel) is int
            and 0 <= track < len(score.tracks) and 0 <= channel < 16
        ):
            raise ValueError('Invalid MIDI route')
        if division is not None:
            organ.layout.require_division(division)

    for tick, state in score.automation.items():
        if (
            type(tick) is not int or tick < 0 or not isinstance(state, dict)
            or set(state) - {'stops', 'couplers', 'trem'}
        ):
            raise ValueError('Invalid automation point')
        if 'stops' in state and any(
            type(index) is not int or not 0 <= index < len(organ.registration)
            for index in state['stops']
        ):
            raise ValueError('Automation refers to a missing stop')
        if 'couplers' in state:
            couplers = state['couplers']
            for source, destination in couplers:
                organ.layout.require_division(source)
                organ.layout.require_division(destination)
                if source == destination:
                    raise ValueError('Invalid self-coupler')
            if len(set(map(tuple, couplers))) != len(couplers):
                raise ValueError('Duplicate coupler')
        for division, (rate, depth) in state.get('trem', {}).items():
            organ.layout.require_division(division)
            if not (0.1 <= rate <= 12 and 0 <= depth <= 0.5):
                raise ValueError('Invalid wind tremulant')
