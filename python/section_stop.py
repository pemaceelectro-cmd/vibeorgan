"""Section-first portable stop model. No historical rank/footage overrides."""
from dataclasses import dataclass, field
import math
import numpy as np
from division_routing import DEFAULT_DIVISION, zone_id
from json_io import write_json_atomic, require_number, require_list
from stop_io import (Voice, Pipe, check_gain, check_curve, load_voice,
                     MAX_PIPES, check_detune, stop_path, FORMAT)

STOP_VERSION = 11
MAX_LIBRARY_VOICES = 256


@dataclass(eq=False)
class Section:
    start: int
    gain: float = 1.
    pipes: list[Pipe] = field(default_factory=list)

    def resolve(self, midi, sr=48000):
        return tuple(pipe.resolve(midi, self.gain, sr) for pipe in self.pipes)

    def unisons(self, pipe):
        return [p for p in self.pipes
                if math.isclose(p.ratio, pipe.ratio, rel_tol=1e-12, abs_tol=0.)]


class Stop:
    def __init__(self):
        self.name = 'New stop'
        self.library = {}
        self.sections = {0: Section(0)}
        self.master = 1.
        self.division_id = DEFAULT_DIVISION

    def add_voice(self, voice):
        for key, existing in self.library.items():
            if existing.same_as(voice):
                return key
        if len(self.library) >= MAX_LIBRARY_VOICES:
            raise ValueError("Maximum 256 library voices")
        key = next(str(i) for i in range(len(self.library) + 1) if str(i) not in self.library)
        self.library[key] = voice
        return key

    def import_voice(self, path):
        return self.add_voice(load_voice(path))

    def add_break(self, start):
        if type(start) is not int or not 0 < start < 128:
            raise ValueError('Breaks must start on a MIDI key from 1 to 127')
        if start in self.sections:
            raise ValueError('This break already exists')
        self.sections[start] = Section(start)

    def remove_break(self, start):
        if start == 0:
            raise ValueError('The initial section cannot be removed')
        del self.sections[start]

    def section_at(self, midi):
        if type(midi) is not int or not 0 <= midi <= 127:
            raise ValueError('Invalid MIDI key')
        return self.sections[max(k for k in self.sections if k <= midi)]

    def end(self, start):
        return min((k for k in self.sections if k > start), default=128) - 1

    def add_pipe(self, start, voice_id, gain=1., curve=None, detune_cents=0.):
        section = self.sections[start]
        if len(section.pipes) >= MAX_PIPES:
            raise ValueError('Maximum 32 pipes per section')
        pipe = Pipe(voice_id, self.library[voice_id], gain,
                    np.ones(128) if curve is None else curve, detune_cents)
        section.pipes.append(pipe)
        return pipe

    def spread_unisons(self, start, pipe, spacing):
        spacing = check_detune(spacing)
        if spacing < 0:
            raise ValueError('Spacing must be non-negative')
        section = self.sections[start]
        if pipe not in section.pipes:
            raise ValueError('Select a pipe in this section')
        group = section.unisons(pipe)
        if len(group) < 2:
            raise ValueError('No other pipe with the same nominal footage in this section')
        offsets = [check_detune((i - (len(group) - 1) / 2) * spacing) for i in range(len(group))]
        for p, cents in zip(group, offsets):
            p.detune_cents = cents
        return offsets

    def replace_voice(self, key, voice):
        """Replace a library definition in all sections, preserving pipe controls."""
        if key not in self.library:
            raise ValueError('Unknown voice ID')
        if not isinstance(voice, Voice):
            raise ValueError('Invalid voice definition')
        self.library[key] = voice
        for section in self.sections.values():
            for pipe in section.pipes:
                if pipe.voice_id == key:
                    pipe.definition = voice

    def remove_voice(self, key):
        if any(p.voice_id == key for s in self.sections.values() for p in s.pipes):
            raise ValueError('Remove this voice from all sections first')
        del self.library[key]

    def resolve(self, midi, sr=48000):
        return self.section_at(midi).resolve(midi, sr)

    def encode(self):
        if not isinstance(self.name, str) or not self.name.strip():
            raise ValueError('Enter a stop name')
        if len(self.library) > MAX_LIBRARY_VOICES:
            raise ValueError("Maximum 256 library voices")
        sections = []
        for start, section in sorted(self.sections.items()):
            if start != section.start or type(start) is not int or not 0 <= start <= 127:
                raise ValueError('Invalid section start')
            if len(section.pipes) > MAX_PIPES:
                raise ValueError('Maximum 32 pipes per section')
            pipes = []
            for pipe in section.pipes:
                if pipe.voice_id not in self.library or pipe.definition is not self.library[pipe.voice_id]:
                    raise ValueError('Missing pipe voice')
                pipes.append({'voice_id': pipe.voice_id, 'gain': check_gain(pipe.gain),
                              'detune_cents': check_detune(pipe.detune_cents),
                              'note_gains': check_curve(pipe.curve).tolist()})
            sections.append({'start_midi': start, 'gain': check_gain(section.gain), 'pipes': pipes})
        if not sections or sections[0]['start_midi'] != 0:
            raise ValueError('Missing initial section')
        return {'format': FORMAT, 'version': STOP_VERSION, 'gain_unit': 'linear',
                'name': self.name, 'master_gain': check_gain(self.master),
                'division_id': zone_id(self.division_id),
                'voices': [{'id': key, 'source': voice.source, 'voice': voice.encode()} for key, voice in self.library.items()],
                'sections': sections}

    @classmethod
    def decode(cls, data):
        if not isinstance(data, dict) or set(data) != {'format', 'version', 'gain_unit', 'name', 'master_gain', 'division_id', 'voices', 'sections'} or data.get('format') != FORMAT or type(data.get('version')) is not int or data.get('version') != STOP_VERSION or data.get('gain_unit') != 'linear':
            raise ValueError('Unsupported stop format; create a current version 11 stop')
        out = cls()
        out.name = data['name']
        out.master = check_gain(require_number(data['master_gain']))
        out.division_id = zone_id(data['division_id'])
        for item in require_list(data['voices'], MAX_LIBRARY_VOICES):
            if not isinstance(item, dict) or set(item) != {'id', 'source', 'voice'}:
                raise ValueError('Invalid voice entry')
            key = item['id']
            if not isinstance(key, str) or not key or key in out.library:
                raise ValueError('Invalid or duplicate voice ID')
            voice = item['voice']
            out.library[key] = Voice.from_data(voice, item.get('source', ''))
        seen = set()
        for section in require_list(data['sections'], 22):
            if not isinstance(section, dict) or set(section) != {'start_midi', 'gain', 'pipes'}:
                raise ValueError('Invalid section entry')
            start = section['start_midi']
            if type(start) is not int or start in seen:
                raise ValueError('Invalid or duplicate section')
            seen.add(start)
            if start != 0:
                out.add_break(start)
            out.sections[start].gain = check_gain(require_number(section['gain']))
            for pipe in require_list(section['pipes'], MAX_PIPES):
                if not isinstance(pipe, dict) or set(pipe) != {'voice_id', 'gain', 'note_gains', 'detune_cents'}:
                    raise ValueError('Invalid pipe entry')
                out.add_pipe(start, pipe['voice_id'], require_number(pipe['gain']),
                             [require_number(v) for v in require_list(pipe['note_gains'], 128)],
                             require_number(pipe['detune_cents']))
        if 0 not in seen:
            raise ValueError('Missing initial section')
        out.encode()
        return out

    def save(self, path):
        return write_json_atomic(stop_path(path), self.encode())
