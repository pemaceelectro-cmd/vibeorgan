"""Offline rendering: events, polyphony, acoustics and WAV export.

No Tkinter dependency. Each engine owns its DSP states.
"""
import collections
import math
import os
import tempfile
import wave
from pathlib import Path

import numpy as np
from engine_utils import SAMPLE_RATE as SR

from organ_model import Organ
from midi_score import validate_routing
from offline_parallel import PipeBatchRenderer
from division_wind import NO_LOAD, DivisionWind, WindHistory
from offline_kernels import accumulate, accumulate_stereo, pcm24
from bank_io import MODELS
from jet_drive import RING as JET_RING
from pipe_runtime import RELEASE_SECONDS as RING_SECONDS
from stop_audio import StopAudio
from pitch_resampler import PitchBus, ratios

# MIDI rendering uses 1024-sample blocks, independent of voice block size.
BLOCK = 1024

# Offline engine: manages registration, physical voices and acoustic buses.
# The optional pool renders pipes, not the Tk interface.
class OfflineEngine:
    """Private physical and acoustic states of a rendering session."""
    def __init__(self, organ, wet_db=None, workers=1, a4=440., temperament="Equal"):
        speeds = ratios(a4, temperament)
        self.pitch_buses = [] if a4 == 440 and temperament == "Equal" else [
            PitchBus(r, organ.layout.pitch_channels())
            for r in (speeds[:1] if temperament == "Equal" else speeds)]
        # One wind per source clock: the tremulant keeps its real speed, not a resampled one.
        self.winds = [DivisionWind(organ.layout.divisions, organ.wind_supply, SR*bus.ratio)
                      for bus in self.pitch_buses] or [
                          DivisionWind(organ.layout.divisions, organ.wind_supply)]
        self.trem_state = self.winds[0].tremulants
        # With source clocks the reservoirs run once, on the output clock, and every source
        # clock reads their pressure (as the native engine).
        self.supply_wind = DivisionWind(organ.layout.divisions, organ.wind_supply) \
            if self.pitch_buses and self.winds[0].supply else None
        self.wind_history = WindHistory(len(self.supply_wind.pressure)) if self.supply_wind else None
        self.wind_counts = [0]*len(self.pitch_buses)
        self.batch = PipeBatchRenderer(workers)
        self.organ = organ
        self.audio = StopAudio(SR, organ.layout, native=False)
        if wet_db is not None and (not math.isfinite(wet_db) or not -80 <= wet_db <= 24):
            raise ValueError('Wet: -80 to +24 dB')
        # Equal-power VibeVerb mix: wet/dry amplitude ratio = tan(pi*mix/2).
        self.audio.set_preview_wet(None if wet_db is None else 0. if wet_db <= -80 else 2/math.pi*math.atan(10**(wet_db/20)))
        for zone, (room, _, _) in self.audio.bus.engines.items():
            room.knobs[9] = self.audio.bus._render_targets[zone][1][9]
        if self.audio.bus.late is not None:
            self.audio.bus.late.knobs[9] = next(iter(self.audio.bus._render_targets.values()))[1][9]
        self.active = {}
        self.refs = collections.Counter()
        self.tails = []
        self.keys = collections.defaultdict(list)
        self.seed = 12345
        self.missing = 0
        self.max_pipes = 0
        self.started = 0
        self.held = collections.defaultdict(list)
        self.trem = {}
        self.clock = 0
        self.zone_div = {}

    @property
    def release_seconds(self):
        """Longest release of the enabled and automated stops: wind envelope, then ring-down."""
        longest = 0.
        for entry in self.organ.registration:
            for section in entry.stop.sections.values():
                for pipe in section.pipes:
                    column = MODELS[pipe.kind].PARAM_INDEX
                    wind = float(np.max(pipe.bank[:, column['windRelease']]))
                    if pipe.kind == 'reed':
                        seconds = min(1., wind) + RING_SECONDS
                    else:
                        jet = dict(pipe.definition.character).get('jet_drive') == 1
                        chiff = float(np.max(pipe.bank[:, column['chiffRelease']]))
                        seconds = max(.08*wind, .05*chiff) + (JET_RING if jet else RING_SECONDS)
                    longest = max(longest, seconds)
        return longest

    def _speak(self, stop, note):
        """Pipes of one stop and key. A pipe that still rings speaks again from its current
        state: it is the same pipe."""
        ringing = {e.owner: job for job in self.tails
                   if (e := job[0]).owner[:2] == (id(stop), note) and not e.runtime.finished}
        voices = []
        for rank, r in enumerate(stop.section_at(note).resolve(note, SR)):
            if not r.audible:
                continue
            owner = (id(stop), note, rank)
            if owner in ringing:
                job = ringing[owner]
                self.tails.remove(job)
                job[0].gate = True
                voices.append(job[:3])
                continue
            self.seed += 1
            e = self.audio._prepare_engine(r, self.seed)
            e.owner = owner
            zone = self.organ.layout.zone_for(stop.division_id, note).id
            self.zone_div[zone] = stop.division_id
            self.audio.place(e, zone, note, self.organ.compass(stop.division_id), rank)
            voices.append((e, r.gain*stop.master, zone))
            self.started += 1
        return voices

    def _silence(self, key):
        for e, g, z in self.active.pop(key):
            e.gate = False
            self.tails.append((e, g, z, e.release_samples))

    def on(self, source, division, note):
        """A command may share an active pipe through a coupler."""
        self.held[source].append((division, note))
        pipes = []
        for stop in self.organ.stops_for_key(note, division):
            key = (id(stop), note)
            if not self.refs[key]:
                self.active[key] = self._speak(stop, note)
            self.refs[key] += 1
            pipes.append(key)
        if not any(self.active[k] for k in pipes):
            self.missing += 1
        self.keys[source].append(pipes)
        self.max_pipes = max(self.max_pipes, sum(map(len, self.active.values())))
    def off(self, source):
        """Release a pipe only when its last command disappears."""
        if not self.keys.get(source):
            return
        self.held[source].pop(0)
        if not self.held[source]:
            del self.held[source]
        pipes = self.keys[source].pop(0)
        if not self.keys[source]:
            del self.keys[source]
        for key in pipes:
            self.refs[key] -= 1
            if self.refs[key] == 0:
                del self.refs[key]
                self._silence(key)
    def change(self, state):
        """Reconcile the registration with keys that are still held."""
        if 'trem' in state:
            for d, (rate, depth) in state['trem'].items():
                self.organ.layout.require_division(d)
                if not (.1 <= rate <= 12 and 0 <= depth <= .5):
                    raise ValueError('Invalid wind tremulant')
            self.trem = state['trem']
        if 'stops' not in state and 'couplers' not in state:
            return
        if 'stops' in state:
            enabled = set(state['stops'])
            for i, e in enumerate(self.organ.registration):
                e.enabled = i in enabled
        if 'couplers' in state:
            self.organ.set_couplers(state['couplers'])
        desired = collections.Counter()
        mapping = {}
        for source, held in self.held.items():
            mapping[source] = []
            for division, note in held:
                keys = []
                for stop in self.organ.stops_for_key(note, division):
                    key = (id(stop), note)
                    keys.append(key)
                    desired[key] += 1
                    if key not in self.active:
                        self.active[key] = self._speak(stop, note)
                mapping[source].append(keys)
        for key in list(self.active):
            if key not in desired:
                self._silence(key)
        self.refs = desired
        self.keys = collections.defaultdict(list, mapping)
        self.max_pipes = max(self.max_pipes, sum(map(len, self.active.values())))
    def all_off(self):
        for key in list(self.keys):
            while key in self.keys:
                self.off(key)
    def close(self):
        self.batch.close()
    def _render_sources(self, n, jobs, wind, reservoirs=None):
        """Advance the physical models on one source clock."""
        if n == 0:
            return {}, [job for job in jobs if job[3] >= 0]
        signals = {}
        work = np.empty(n, dtype=np.float64)
        # One pressure curve per division on the sample clock, read directly by the kernels.
        held = ((e, self.zone_div[z]) for voices in self.active.values() for e, _, z in voices)
        factors = wind.block(n, self.trem, wind.loads(held) if reservoirs is None else NO_LOAD,
                             reservoirs)
        def mix(z):
            if z not in signals:
                signals[z] = np.zeros(n)
            return signals[z]
        def pipe(e, z, out):
            mods = factors[self.zone_div[z]]
            e.process_into(out, mods)
        rendered = self.batch.render(jobs, factors, self.zone_div, n)
        remaining = []
        for i, (e, g, z, left) in enumerate(jobs):
            k = n if left < 0 else min(n, left)
            if rendered is None:
                samples = work[:k]
                pipe(e, z, samples)
            else:
                samples = rendered[i]
            mid, side = getattr(e, 'pipe_pan', (1., 0.))
            if side:
                accumulate_stereo(mix(z), mix((z, 'side')), samples, g*mid, g*side)
            else:
                accumulate(mix(z), samples, g)
            if left >= 0:
                if left > k and not e.runtime.finished:
                    remaining.append((e, g, z, left-k))
                else:
                    self.audio.pool.retire(e)
        return signals, remaining

    def render(self, n):
        """Convert source clocks before spatial processing at fixed SR."""
        jobs = [(e, g, z, -1) for voices in self.active.values() for e, g, z in voices]
        jobs.extend(self.tails)
        if not self.pitch_buses:
            signals, self.tails = self._render_sources(n, jobs, self.winds[0])
        else:
            signals, self.tails = {}, []
            groups = [[] for _ in self.pitch_buses]
            for job in jobs:
                groups[job[0].pitch_class % len(groups)].append(job)
            history = self.wind_history
            if history is not None:
                held = ((e, self.zone_div[z]) for voices in self.active.values() for e, _, z in voices)
                history.push(self.supply_wind.reservoir_curves(n, self.supply_wind.loads(held)))
            for k, (bus, group, wind) in enumerate(zip(self.pitch_buses, groups, self.winds)):
                count = bus.source_count(n)
                shared = None
                if history is not None:
                    shared = history.read(0, self.wind_counts[k], bus.ratio, count)
                    self.wind_counts[k] += count
                    wind.pressure = list(self.supply_wind.pressure)
                source, tails = self._render_sources(count, group, wind, shared)
                self.tails.extend(tails)
                for z, samples in bus.mix(source, n).items():
                    if z in signals:
                        signals[z] += samples
                    else:
                        signals[z] = samples
        self.clock += n
        out = np.empty((n, 2))
        self.audio.bus.render(signals, out)
        out *= self.organ.master
        if not np.isfinite(out).all():
            raise FloatingPointError('Non-finite room output')
        return out

def next_preview_start(score, routes, start, speed=1., transpose=0):
    """Return the first routed MIDI attack at or after the requested sample."""
    if not math.isfinite(speed) or not .1 <= speed <= 4:
        raise ValueError('Tempo factor: 0.1–4')
    if not math.isfinite(start) or start < 0:
        raise ValueError('Invalid preview start')
    if type(transpose) is not int or not -48 <= transpose <= 48:
        raise ValueError('Transpose: -48 to +48')
    first = round(start * SR)
    for seconds, track, msg in score.events:
        if isinstance(msg, dict) or msg.type != 'note_on' or not msg.velocity:
            continue
        if not routes.get((track, msg.channel)) or not 0 <= msg.note + transpose <= 127:
            continue
        sample = round(seconds / speed * SR)
        if sample >= first:
            return sample / SR
    raise ValueError('No routed MIDI note at or after the preview position')


# Event scheduling: split rendering at note and registration changes,
# then pass segments to OfflineEngine.
def render(score, organ, routes, *, speed=1., transpose=0, wet_db=None, start=0., length=None,
           tail=None, gain_db=0., workers=1, a4=440., temperament="Equal", sink, progress=lambda x:None, cancel=lambda:False):
    if not math.isfinite(speed) or not .1 <= speed <= 4:
        raise ValueError('Tempo factor: 0.1–4')
    if not math.isfinite(start) or start < 0:
        raise ValueError('Invalid start')
    if length is not None and (not math.isfinite(length) or length <= 0):
        raise ValueError('Invalid length')
    if wet_db is not None and (not math.isfinite(wet_db) or not -80 <= wet_db <= 24):
        raise ValueError('Wet: -80 to +24 dB')
    if not math.isfinite(gain_db) or not -80 <= gain_db <= 24:
        raise ValueError('Gain: -80 to +24 dB')
    if type(transpose) is not int or not -48 <= transpose <= 48:
        raise ValueError('Transpose: -48 to +48')
    validate_routing(score, organ, routes)
    if cancel():
        raise InterruptedError('Cancelled')
    from native_engine import requested, NativeOfflineEngine
    backend = NativeOfflineEngine if requested() else OfflineEngine
    engine = backend(Organ.decode(organ.encode()), wet_db, workers, a4, temperament)
    try:
        if tail is None:
            tail = engine.tail_seconds if hasattr(engine, "tail_seconds") else engine.audio.bus.tail_samples/SR + engine.release_seconds
        if not math.isfinite(tail) or not 0 <= tail <= 120:
            raise ValueError('Tail: 0–120 seconds')
        end_music = round(score.duration/speed*SR)
        first = round(start*SR)
        end = end_music+round(tail*SR) if length is None else first+round(length*SR)
        if first >= end or first >= end_music+round(tail*SR):
            raise ValueError('Start is after end')
        events = [(round(t/speed*SR), i, m, note_id)
                  for t, i, m, note_id in score.render_events]
        events.append((end_music, -1, None, None))
        pos = 0
        index = 0
        sustain = {}
        deferred = collections.defaultdict(list)
        gain = 10**(gain_db/20)
        while pos < end:
            if cancel():
                raise InterruptedError('Cancelled')
            while index < len(events) and events[index][0] <= pos:
                _, i, m, note_id = events[index]
                index += 1
                if m is None:
                    engine.all_off()
                    continue
                if isinstance(m, dict):
                    engine.change(m)
                    continue
                route = (i, m.channel)
                division = routes.get(route)
                if not division:
                    continue
                if m.type == 'control_change':
                    if m.control == 64:
                        sustain[route] = m.value >= 64
                        if not sustain[route]:
                            for k in deferred.pop(route, []):
                                engine.off(k)
                    elif m.control == 121:
                        sustain[route] = False
                        for k in deferred.pop(route, []):
                            engine.off(k)
                    elif m.control in (120, 123):
                        for k in list(engine.keys):
                            if k[:2] == route:
                                engine.off(k)
                        deferred.pop(route, None)
                    continue
                note = m.note+transpose
                # A release for a silenced note must leave later attacks alone.
                key = (*route, note_id)
                if not 0 <= note <= 127:
                    continue
                if m.type == 'note_on' and m.velocity:
                    engine.on(key, division, note)
                elif key in engine.keys:
                    if sustain.get(route):
                        deferred[route].append(key)
                    else:
                        engine.off(key)
            boundary = events[index][0] if index < len(events) else end
            n = min(BLOCK, end-pos, boundary-pos)
            if pos < first:
                n = min(n, first-pos)
            if n <= 0:
                continue
            out = engine.render(n)*gain
            if pos >= first:
                sink(out)
            pos += n
            progress(pos/end)
        return {'pipes_started': engine.started, 'peak_polyphony': engine.max_pipes, 'silent_note_ons': engine.missing}
    finally:
        engine.close()


def export_wav(path, score, organ, routes, *, normalize=True, **options):
    # Float spool permits two-pass peak normalization without storing the piece in RAM.
    peak = 0.
    frames = 0
    target = Path(path)
    tmp = None
    with tempfile.TemporaryFile() as spool:
        def sink(x):
            nonlocal peak, frames
            peak = max(peak, float(np.max(np.abs(x))))
            frames += len(x)
            spool.write(x.astype('<f8', copy=False).tobytes())
        stats = render(score, organ, routes, sink=sink, **options)
        scale = 10**(-1/20)/peak if normalize and peak else 1.
        if frames*6 >= 0xffffffff-64:
            raise ValueError('WAV exceeds classic RIFF 4 GiB limit')
        spool.seek(0)
        rng = np.random.default_rng(42)
        try:
            fd, tmp = tempfile.mkstemp(suffix='.wav', dir=target.parent)
            os.close(fd)
            with wave.open(tmp, 'wb') as w:
                w.setnchannels(2)
                w.setsampwidth(3)
                w.setframerate(SR)
                while True:
                    if options.get('cancel', lambda:False)():
                        raise InterruptedError('Cancelled')
                    raw = spool.read(65536*16)
                    if not raw:
                        break
                    x = np.frombuffer(raw, dtype='<f8')
                    b = pcm24(x, scale, rng.random(x.size)-rng.random(x.size))
                    w.writeframesraw(b.tobytes())
            os.replace(tmp, target)
            tmp = None
        finally:
            if tmp is not None:
                os.unlink(tmp)
    return dict(stats, frames=frames, peak=peak, scale=scale, clipped=peak*scale > 1)
