"""Prepare immutable playback commands outside the callback; mix by zone inside it."""
from typing import NamedTuple
from numba import njit
import numpy as np

from bank_io import MODELS
from division_routing import DEFAULT_DIVISION
from engine_utils import apply_parameters
from gain_ui import gain_to_db
from organ_layout import default_layout
from zone_audio import ZoneBus

from voice_pool import VoicePool, compact_delay
from pitch_resampler import PitchBus, ratios
from division_wind import NO_LOAD, DivisionWind, WindHistory, aperture
from pipe_stereo import gains, position_angle, realtime_gains

MAX_ACTIVE_VOICES = 64
MAX_RELEASE_VOICES = 64
TRANSITION_SECONDS = .008
RELEASE_SECONDS = .15


class PlaybackCommand(NamedTuple):
    revision: int
    voices: tuple
    master: float
    bus: ZoneBus
    widths: dict
    pitch_buses: tuple
    winds: tuple = ()      # one DivisionWind per source clock, when the organ has reservoirs
    supply: object = None  # with source clocks: the reservoirs, run once on the output clock


@njit(cache=True, nogil=True)
def mix_pan(samples, mid_bus, side_bus, mid, side, target_mid, target_side, step, left):
    square = step*step
    cosine = 1.-.5*square
    sine = step*(1.-square/6.)
    for i, sample in enumerate(samples):
        mid_bus[i] += mid*sample
        side_bus[i] += side*sample
        if left:
            left -= 1
            if left:
                mid, side = cosine*mid+sine*side, cosine*side-sine*mid
            else:
                mid, side = target_mid, target_side
    return mid, side, left


def engine_class(kind):
    model = MODELS[kind]
    return model.OrganJetDrive if kind == 'flue' else model.OrganReed


def division_of(zone):
    """Division of a C or C-sharp windchest (zone ids are <division>_<side>)."""
    return zone.rsplit('_', 1)[0]


class StopAudio:
    def __init__(self, sr=48000, layout=None, *, native=None):
        from native_engine import requested
        self.use_native = (requested() if native is None else native) and sr == 48000
        self.sr = sr
        self.pool = VoicePool()
        self.needs_reset = False
        self.layout = layout or default_layout()
        self.preview_wet = None
        self.bus = self._build_bus(self.layout)
        self.command = PlaybackCommand(0, (), 1., self.bus, self._widths(), ())
        self.rev = -1
        self.audio_bus = None
        self.active = []
        self.tail = []
        self.slots = ()
        self.pending_slots = ()
        self.peak = 0.
        self.status = ''
        self.underflows = 0
        self.last_error = ''
        self.failed_revision = None
        self.faulted_bus = None
        self.clipping = False
        self._work = np.empty(0, dtype=np.float64)
        self._mix_buffers = {}
        self.a4, self.temperament = 440., "Equal"
        self.pitch_buses = ()
        self.winds, self.wind_key, self.supply_wind = (), None, None
        self.native_document = None
        self.native_command = None
        self.native_audio = None
        self.native_key = None
        if not self.use_native:
            for kind in MODELS:
                engine_class(kind)(sr=sr).warmup()
        if not self.use_native:
            mix_pan(self._work, self._work, self._work, 1., 0., 1., 0., 0., 0)

    def _widths(self):
        return {zone.id: self.layout.stereo_width*zone.stereo_width/10000.
                for zone in self.layout.zones}

    def _build_bus(self, layout):
        from native_engine import NativeZoneBus
        bus = (NativeZoneBus if self.use_native else ZoneBus)(self.sr, layout, (z.id for z in layout.zones), live_stereo=True)
        bus.set_preview_wet(self.preview_wet)
        return bus

    def _new_pitch_buses(self):
        speeds = ratios(self.a4, self.temperament)
        if self.a4 == 440 and self.temperament == "Equal":
            return ()
        if self.temperament == "Equal":
            speeds = speeds[:1]
        channels = self.layout.pitch_channels(live=True)
        buses = tuple(PitchBus(r, channels) for r in speeds)
        buses[0].mix({}, 0)  # Warm the kernels without consuming any source samples.
        return buses

    def set_tuning(self, a4, temperament):
        """Call only with the preview transport stopped."""
        ratios(a4, temperament)
        self.a4, self.temperament = a4, temperament
        self.reset_output()

    def set_preview_wet(self, wet):
        """Session-only monitor control; no new playback command or room."""
        self.bus.set_preview_wet(wet)
        self.preview_wet = wet

    def _publish(self, voices, master):
        buses = self.command.pitch_buses if self.bus is self.command.bus else self._new_pitch_buses()
        self.command = PlaybackCommand(self.command.revision + 1, tuple(voices),
                                       float(master), self.bus, self._widths(), buses, self.winds,
                                       self.supply_wind)

    def set_layout(self, layout):
        self.native_document = None
        self.native_command = None
        """Only a changed room resets the reverb tails; validate before replacing it."""
        if layout == self.layout:
            self.release()
            return
        if self.layout.differs_only_in_width(layout):
            self.layout = layout.validate()
            self.command = self.command._replace(widths=self._widths())
            return
        bus = self._build_bus(layout)
        self.layout, self.bus = layout, bus
        self.slots = self.pending_slots = ()
        self._publish((), self.command.master)

    def reset_output(self):
        """Publish a clean bus after a device restart or unrecoverable DSP fault."""
        self.native_document = self.native_command = None
        self.native_audio = self.native_key = None
        self.bus = self._build_bus(self.layout)
        self.slots = self.pending_slots = ()
        self._publish((), self.command.master)
        self.underflows = 0
        self.needs_reset = False
        self.last_error = self.status = ''

    def discard(self):
        """Transport is stopped: no callback can access the retired state."""
        self.native_document = self.native_command = None
        self.native_audio = self.native_key = None
        self.active.clear()
        self.tail.clear()
        self.audio_bus = None
        self.rev = -1
        self.slots = self.pending_slots = ()
        self._publish((), self.command.master)
        self.needs_reset = True
        self.last_error = self.status = ""
        self.peak = 0.
        self.clipping = False

    def recover(self):
        if self.needs_reset or self.faulted_bus is self.bus:
            self.reset_output()
            self.needs_reset = False

    def ensure_zone(self, key):
        if key not in self.bus.engines:
            raise ValueError(f'Acoustic zone {key!r} has not been prepared')

    def _prepare_engine(self, resolved, seed):
        pipe = resolved.pipe
        from native_engine import NativePipe
        if self.use_native:
            engine = NativePipe(pipe.kind, pipe.bank[resolved.midi], resolved.frequency, seed,
                                dict(pipe.definition.character))
        else:
            engine = self.pool.acquire(pipe.kind, engine_class(pipe.kind), self.sr, seed)
            apply_parameters(engine, MODELS[pipe.kind].PARAMS, pipe.bank[resolved.midi])
            engine.freq = resolved.frequency
            engine.character = dict(pipe.definition.character)
            if pipe.kind == 'flue':
                engine.register, engine.pipe_note = pipe.definition.name, resolved.midi
            engine.aperture = aperture(pipe.kind, engine)
        engine.pitch_class = resolved.midi % 12
        engine.pipe_pan = (1., 0.)
        engine.pipe_angle = engine.pipe_width = 0.
        engine.pipe_pan_left = 0
        engine.pipe_pan_target_angle = engine.pipe_pan_step = 0.
        if not isinstance(engine, NativePipe):
            compact_delay(engine, pipe.kind)
            engine.reset_state()
            engine.warmup()
        engine.gate = True
        return engine

    def prepare(self, section, midi, seed=None):
        self.recover()
        prepared, info, slots = [], [], []
        for i, resolved in enumerate(section.resolve(midi, self.sr)):
            pipe = resolved.pipe
            if not resolved.audible:
                info.append(f'{pipe.name}: {resolved.reason or "muted"}')
                continue
            engine = self._prepare_engine(resolved, None if seed is None else seed+i)
            prepared.append((engine, resolved.gain))
            slots.append(resolved.slot)
            engine.pipe_rank = i
            info.append(f'{pipe.name}: {resolved.frequency:.2f} Hz (row {midi}, '
                        f'{gain_to_db(resolved.output_gain):.1f} dB)')
        self.pending_slots = tuple(slots)
        return tuple(prepared), info

    def publish(self, prepared, master, division=DEFAULT_DIVISION, *, midi, compass=(0, 127)):
        self.native_command = self.native_document = None
        zone = self.layout.zone_for(division, midi).id
        self.ensure_zone(zone)
        self.slots = self.pending_slots if prepared else ()
        for engine, _ in prepared:
            self.place(engine, zone, midi, compass, engine.pipe_rank)
        self._publish(((engine, gain, zone) for engine, gain in prepared), master)

    def place(self, engine, zone, midi, compass, rank):
        source = self.layout.get(zone)
        engine.pipe_angle = position_angle(source, midi, compass, rank)
        engine.pipe_width = source.stereo_width*self.layout.stereo_width/10000.
        engine.pipe_pan_target_angle = engine.pipe_angle*engine.pipe_width
        engine.pipe_pan = gains(engine.pipe_pan_target_angle)

    def publish_registration(self, organ, midi, seed=None, *, division=None):
        """Sum native and coupled enabled stops into their own C/C-sharp buses."""
        enabled = tuple(organ.stops_for_key(midi, division))
        for stop in enabled:
            organ.layout.require_division(stop.division_id)
        if self.layout != organ.layout:
            self.set_layout(organ.layout)
        self.recover()
        count = sum(r.audible for stop in enabled for r in stop.section_at(midi).resolve(midi, self.sr))
        from native_engine import NativeEngine
        if self.sr == 48000 and self.use_native:
            if not count:
                self.release()
                return 0
            # Compare immutable snapshots; load/compile only when the document
            # or tuning changed. The callback never compiles a bank.
            snapshot = (organ.encode(), self.a4, self.temperament)
            if snapshot != self.native_document or self.native_command is None:
                from organ_model import Organ
                preview = Organ.decode(snapshot[0]); preview.master = 1.
                engine = NativeEngine(preview)
                from pitch_resampler import TEMPERAMENTS
                if not engine.call('tuning', self.a4, TEMPERAMENTS.index(self.temperament)):
                    raise ValueError('Native tuning setup failed')
                self.native_document = snapshot
            else:
                engine = self.native_command[0]
            keys = tuple((engine.divisions[d], midi) for d in (organ.layout.divisions if division is None else (division,)))
            self.native_command = (engine, keys, organ.master)
            return count
        self.native_document = self.native_command = None
        if count > MAX_ACTIVE_VOICES:
            raise ValueError(f"Preview requires {count} pipes; maximum is {MAX_ACTIVE_VOICES}")
        voices = []
        for i, stop in enumerate(enabled):
            prepared, _ = self.prepare(stop.section_at(midi), midi,
                                       None if seed is None else seed+100*i)
            zone = self.layout.zone_for(stop.division_id, midi).id
            for engine, gain in prepared:
                self.place(engine, zone, midi, organ.compass(stop.division_id), engine.pipe_rank)
                voices.append((engine, gain*stop.master, zone))
        self.slots = self.pending_slots = ()
        self._set_wind(organ)
        self._publish(voices, organ.master)
        return len(voices)

    def _set_wind(self, organ):
        """Keep the reservoirs running between notes; rebuild them when their settings change."""
        supply = organ.wind_supply
        key = (repr(supply), self.a4, self.temperament) if supply and supply['enabled'] else None
        if key == self.wind_key:
            return
        speeds = ratios(self.a4, self.temperament)
        if self.temperament == "Equal":
            speeds = speeds[:1]
        self.winds = () if key is None else tuple(
            DivisionWind(organ.layout.divisions, supply, self.sr*r) for r in speeds)
        pitched = self.a4 != 440 or self.temperament != "Equal"
        self.supply_wind = DivisionWind(organ.layout.divisions, supply, self.sr) \
            if key is not None and pitched else None
        if self.supply_wind is not None:
            self.supply_wind.history = WindHistory(len(self.supply_wind.pressure))
            self.supply_wind.counts = [0]*len(speeds)
        self.wind_key = key

    def release(self):
        if self.native_command is not None:
            self.native_command = (self.native_command[0], None, self.native_command[2])
        self.slots = ()
        self._publish((), self.command.master)

    def relevel(self, section, midi, master, division=DEFAULT_DIVISION):
        zone = self.layout.zone_for(division, midi).id
        command = self.command
        if len(command.voices) != len(self.slots) or any(z != zone for _, _, z in command.voices):
            return False
        desired = {r.slot: r.gain for r in section.resolve(midi, self.sr)
                   if r.audible or (r.frequency is not None and r.slot in self.slots)}
        if set(desired) != set(self.slots):
            return False
        voices = tuple((e, float(desired[k]), z)
                       for (e, _, z), k in zip(command.voices, self.slots))
        self.command = command._replace(voices=voices, master=float(master))
        return True

    def levels(self, master):
        if self.native_command is not None:
            self.native_command = (self.native_command[0], self.native_command[1], float(master))
        self.command = self.command._replace(master=float(master))

    # The following methods run exclusively on the audio thread.
    def _sync_command(self, command):
        if command.bus is not self.audio_bus:
            self.active = []
            self.tail = []
            self.audio_bus = command.bus
            self.faulted_bus = None
            self._mix_buffers.clear()
            self.pitch_buses = command.pitch_buses
        if command.revision != self.rev:
            # A new note uses a short physical continuation; room tails remain.
            # Note-off without replacement gets a longer finite release.
            duration = int(self.sr * (TRANSITION_SECONDS if command.voices else RELEASE_SECONDS))
            if command.voices:
                self.tail = [(e, g, z, min(left, duration)) for e, g, z, left in self.tail]
            for engine, gain, zone in self.active:
                engine.gate = False
                release = duration if command.voices else getattr(engine, "release_samples", duration)
                self.tail.append((engine, gain, zone, release))
            # Bound physical release work. The youngest complete transition wins.
            excess = max(0, len(self.tail)-MAX_RELEASE_VOICES)
            for engine, _, _, _ in self.tail[:excess]:
                self.pool.retire(engine)
            self.tail = self.tail[excess:]
            self.active = list(command.voices)
            self.rev = command.revision
        previous = self.active
        self.active = list(command.voices)
        return previous

    def _mix_for(self, signals, zone, frames):
        if zone not in signals:
            if zone not in self._mix_buffers:
                self._mix_buffers[zone] = np.empty(frames, dtype=np.float64)
            signals[zone] = self._mix_buffers[zone]
            signals[zone].fill(0.)
        return signals[zone]

    def _pan_into(self, signals, zone, frames, engine, samples):
        mid, side = getattr(engine, 'pipe_pan', (1., 0.))
        left = getattr(engine, 'pipe_pan_left', 0)
        if getattr(engine, 'pipe_angle', 0.):
            width = self._render_widths[zone]
            if engine.pipe_width != width:
                engine.pipe_width = width
                current = engine.pipe_pan_target_angle-left*engine.pipe_pan_step
                engine.pipe_pan_target_angle = engine.pipe_angle*width
                engine.pipe_pan_target = realtime_gains(engine.pipe_pan_target_angle)
                left = round(.025*self.sr*self._source_ratio)
                engine.pipe_pan_step = (engine.pipe_pan_target_angle-current)/left
        n = len(samples)
        mid_bus = self._mix_for(signals, zone, frames)[:n]
        if left:
            side_bus = self._mix_for(signals, (zone, 'side'), frames)[:n]
            mid, side, left = mix_pan(samples, mid_bus, side_bus, mid, side,
                                      *engine.pipe_pan_target, engine.pipe_pan_step, left)
            engine.pipe_pan, engine.pipe_pan_left = (mid, side), left
            return
        if side:
            side_bus = self._mix_for(signals, (zone, 'side'), frames)[:n]
            mix_pan(samples, mid_bus, side_bus, mid, side, mid, side, 0., 0)
        else:
            mid_bus += samples

    def _render_active(self, voices, previous, signals, frames, wind):
        work = self._work
        for j, (engine, gain, zone) in enumerate(voices):
            self._process(engine, zone, work, wind)
            if not np.isfinite(work).all():
                reset = getattr(engine, "reset_state", None) or engine.reset
                reset()
                work.fill(0.)
                self.status = 'Non-finite voice reset'
            old = previous[j][1]
            samples = work*(gain if old == gain else np.linspace(old, gain, frames))
            self._pan_into(signals, zone, frames, engine, samples)

    def _render_releases(self, signals, frames, wind):
        work = self._work
        tails = []
        for engine, gain, zone, left in self.tail:
            n = min(left, frames)
            self._process(engine, zone, work[:n], wind)
            if not np.isfinite(work[:n]).all():
                self.status = 'Non-finite release discarded'
                self.pool.retire(engine)
                continue
            if n:
                fade = np.minimum(1., np.arange(left, left-n, -1)/(TRANSITION_SECONDS*self.sr))
                self._pan_into(signals, zone, frames, engine, gain*work[:n]*fade)
            silent = getattr(getattr(engine, 'runtime', None), 'finished', False)
            if left > n and not silent:
                tails.append((engine, gain, zone, left-n))
            else:
                self.pool.retire(engine)
        self.tail = tails

    @staticmethod
    def _process(engine, zone, out, wind):
        if wind is None:
            engine.process_into(out)
        else:
            engine.process_into(out, wind[division_of(zone)][:len(out)])

    def callback(self, outdata, frames, time_info=None, status=None):
        if status:
            self.status = str(status)
            self.underflows += int(bool(getattr(status, 'output_underflow', False)))
        command = self.command
        native = self.native_command
        if native is not None:
            try:
                engine, key, master = native
                if engine is not self.native_audio:
                    self.native_audio, self.native_key = engine, None
                if key != self.native_key:
                    for k in self.native_key or (): engine.call('note', *k, 0)
                    for k in key or (): engine.call('note', *k, 1)
                    self.native_key = key
                wet = self.preview_wet
                if wet is None: wet = self.layout.room.wet
                engine.call('monitor_wet', wet)
                outdata[:] = engine.render(frames) * master
                self._meter_and_clip(outdata, frames)
                self.last_error = ''
            except Exception as exc:
                outdata.fill(0.)
                self.last_error = f'{type(exc).__name__}: {exc}'
                self.status = 'Audio error: ' + self.last_error
            return
        self.native_audio = self.native_key = None
        if self.faulted_bus is command.bus:
            outdata.fill(0.)
            return
        try:
            self._render_block(outdata, frames, command)
        except Exception as exc:
            # Never let a callback exception silently kill the PortAudio stream.
            outdata.fill(0.)
            self.active.clear()
            self.tail.clear()
            self.peak = 0.
            self.clipping = False
            self.last_error = f'{type(exc).__name__}: {exc}'
            self.status = 'Audio error: ' + self.last_error
            self.failed_revision = command.revision
            self.faulted_bus = command.bus

    def _render_sources(self, voices, previous, frames, wind=None, reservoirs=None):
        if frames == 0:
            return {}
        if wind is not None:
            held = ((engine, division_of(zone)) for engine, _, zone in self.active)
            wind = wind.block(frames, loads=NO_LOAD if reservoirs is not None else wind.loads(held),
                              reservoirs=reservoirs)
        if len(self._work) != frames:
            self._work = np.empty(frames, dtype=np.float64)
            self._mix_buffers.clear()
        signals = {}
        self._render_active(voices, previous, signals, frames, wind)
        self._render_releases(signals, frames, wind)
        return signals

    def _render_block(self, outdata, frames, command):
        self.last_error = ''
        previous = self._sync_command(command)
        self._render_widths = command.widths
        self._source_ratio = 1.
        if self.use_native and not self.pitch_buses:
            # Prepare one immutable array of block commands. Both pipe synthesis
            # and gain/pan accumulation run in the native library.
            jobs = []
            for i,(engine,gain,zone) in enumerate(command.voices):
                angle = engine.pipe_angle*self._render_widths[zone]
                jobs.append((engine,True,zone,frames,0,previous[i][1],gain,angle))
            remaining = []
            for engine,gain,zone,left in self.tail:
                n = min(left,frames)
                if n:
                    jobs.append((engine,False,zone,n,left,gain,gain,engine.pipe_angle*self._render_widths[zone]))
                if left > n: remaining.append((engine,gain,zone,left-n))
            self.tail = remaining
            command.bus.render_voices(jobs,outdata)
            self._finish_mix(outdata, frames, command.master)
            return
        if not self.pitch_buses:
            signals = self._render_sources(command.voices, previous, frames,
                                           *command.winds)
        else:
            signals = {}
            old_tails, remaining = self.tail, []
            count = len(self.pitch_buses)
            supply = command.supply if command.winds else None
            if supply is not None:
                held = ((engine, division_of(zone)) for engine, _, zone in self.active)
                supply.history.push(supply.reservoir_curves(frames, supply.loads(held)))
            for k, bus in enumerate(self.pitch_buses):
                self._source_ratio = bus.ratio
                indices = [i for i, v in enumerate(command.voices)
                           if v[0].pitch_class % count == k]
                self.tail = [v for v in old_tails if v[0].pitch_class % count == k]
                needed = bus.source_count(frames)
                shared = None
                if supply is not None:
                    shared = supply.history.read(0, supply.counts[k], bus.ratio, needed)
                    supply.counts[k] += needed
                    command.winds[k].pressure = list(supply.pressure)
                source = self._render_sources([command.voices[i] for i in indices],
                    [previous[i] for i in indices], needed,
                    command.winds[k] if command.winds else None, shared)
                remaining.extend(self.tail)
                for z, samples in bus.mix(source, frames).items():
                    if z in signals:
                        signals[z] += samples
                    else:
                        signals[z] = samples
            self.tail = remaining
        command.bus.render(signals, outdata)
        self._finish_mix(outdata, frames, command.master)

    def _finish_mix(self, outdata, frames, master):
        """Apply preview gain, validate and meter the shared mixer output."""
        outdata *= master
        if not np.isfinite(outdata).all():
            raise FloatingPointError('Non-finite stereo output')
        self._meter_and_clip(outdata, frames)

    def _meter_and_clip(self, outdata, frames):
        """Clip only the preview device boundary, keeping pre-clip metering."""
        self.peak = float(np.max(np.abs(outdata))) if frames else 0.
        self.clipping = self.peak > 1.
        np.clip(outdata, -1., 1., out=outdata)
