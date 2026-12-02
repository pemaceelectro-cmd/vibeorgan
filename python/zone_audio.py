"""VibeVerb source buses. Independent early paths; one shared late FDN.
Prepare all targets outside the audio callback. The callback owns engine state.
"""
from dataclasses import replace
import numpy as np
from vibeverb_dsp import Engine, make_targets, tap
from numba import njit
import math
from organ_layout import number


@njit(cache=True, nogil=True, inline='always')
def path_sample(hist, side_hist, hp, path, sign):
    value = tap(hist, hp, path[0])
    if len(side_hist):
        value += sign*tap(side_hist, hp, path[0])
    return value*path[1]


# Add to out (stereo) and excite (mono); do not clear these arrays here.
# The bus clears them before processing zones. Path 0 is direct sound.
@njit(cache=True, nogil=True)
def render_early(x, side, out, excite, hist, side_hist, pos, paths, knobs, target_wet, gain, sr):
    smooth = 1.-math.exp(-1./(.035*sr))
    for i in range(len(x)):
        knobs[9] += smooth*(target_wet-knobs[9])
        hp = pos % len(hist)
        hist[hp] = x[i]
        if len(side_hist):
            side_hist[hp] = side[i] if len(side) else 0.
        excite[i] += gain*knobs[10]*knobs[7]*tap(hist, hp, knobs[5])
        dg, wg = math.cos(knobs[9]*math.pi/2), math.sin(knobs[9]*math.pi/2)
        for ch in range(2):
            sign = 1. if ch == 0 else -1.
            dry = path_sample(hist, side_hist, hp, paths[ch, 0], sign)
            early = 0.
            for j in range(1, paths.shape[1]):
                early += path_sample(hist, side_hist, hp, paths[ch, j], sign)
            out[i, ch] += gain*knobs[10]*(dg*dry+wg*knobs[6]*early)
        pos += 1
    return pos


# Propagation history and coefficients for one zone, without a private FDN.
class EarlyZone:
    def __init__(self, sr, targets, stereo):
        self.hist = np.zeros(int(np.ceil(max(targets[0][:, :, 0].max(), targets[1][5])))+2)
        self.side_hist = np.zeros(len(self.hist) if stereo else 0)
        self.paths, self.knobs = (a.copy() for a in targets)
        self.pos = 0
        self.side_remaining = 0
    def render(self, x, side, out, excite, target, gain, sr):
        if len(side):
            self.side_remaining = len(self.side_hist)
            history = self.side_hist
        elif self.side_remaining:
            self.side_remaining = max(0, self.side_remaining-len(x))
            history = self.side_hist
        else:
            history = side
        self.pos = render_early(x, side, out, excite, self.hist, history,
                                self.pos, self.paths, self.knobs, target[1][9], gain, sr)


# Acoustic state owner: one zone uses Engine; multiple zones
# share a late Engine. Settings snapshots are published by the control thread.
class ZoneBus:
    def __init__(self, sr, layout, keys, live_stereo=False):
        self.sr = sr
        self.layout = layout.validate()
        self.engines = {}
        self.remaining = {}
        self._silence = np.zeros(0, dtype=np.float64)
        self._scratch = np.empty((0, 2), dtype=np.float64)
        self.tail_samples = int(sr*(1.4*max(layout.room.rt60_bands)+2.))
        keys = tuple(dict.fromkeys(keys))
        channels = set(layout.pitch_channels(live_stereo))
        self.side_keys = {z for z in keys if (z, 'side') in channels}
        self._channels = set(keys) | {(z, 'side') for z in self.side_keys}
        self.shared = len(keys) > 1 or bool(self.side_keys)
        self._empty = np.empty(0, dtype=np.float64)
        self.late = None
        self.late_remaining = 0
        self.early_tails = {}
        self._excite = np.zeros(0, dtype=np.float64)
        for key in keys:
            zone = layout.get(key)
            p = zone.params(layout.room)
            targets = make_targets(p, sr)
            if self.shared:
                if self.late is None:
                    self.late = Engine(sr, p)
                    self.late.warmup()
                    self.late._process_prevalidated(self._silence, targets, 4, self._scratch)
                self.late.validate_targets(targets)
                engine = EarlyZone(sr, targets, key in self.side_keys)
                engine.render(self._silence, self._empty, self._scratch, self._excite, targets, 1., sr)
                self.early_tails[key] = int(np.ceil(max(targets[0][:, :, 0].max(), targets[1][5])))+2
            else:
                engine = Engine(sr, p)
                engine.warmup()
                engine.validate_targets(targets)
            self.engines[key] = (engine, targets, 10**(zone.gain_db/20))
            self.remaining[key] = 0
        self._room_targets = {key: targets for key, (_, targets, _) in self.engines.items()}
        self._render_targets = self._room_targets

    def set_preview_wet(self, wet):
        """Publish a new target snapshot without resetting the running FDN.

        None follows the organ room. A numeric value replaces only the
        equal-power wet/dry control; the DSP smooths changes sample by sample.
        Called by the control thread, never modifies arrays in use by audio.
        """
        if wet is None:
            self._render_targets = self._room_targets
            return
        wet = number(wet, 0., 1., "Preview wet")
        updated = {}
        for key, (paths, knobs) in self._room_targets.items():
            adjusted = knobs.copy()
            adjusted[9] = wet  # VibeVerb mix target (make_targets)
            updated[key] = (paths, adjusted)
        self._render_targets = updated

    def render(self, signals, out):
        """Each signal is the sum of ALL pipes in its zone, before reverb."""
        n = len(out)
        out.fill(0.)
        if any(key not in self._channels for key in signals):
            raise ValueError('Unprepared acoustic zone')
        # Keep buffers private to this bus, which is owned by the callback.
        if len(self._silence) != n:
            self._silence = np.zeros(n, dtype=np.float64)
            self._scratch = np.empty((n, 2), dtype=np.float64)
            self._excite = np.zeros(n, dtype=np.float64)
        silence, scratch = self._silence, self._scratch
        targets_snapshot = self._render_targets
        if self.shared:
            self._excite.fill(0.)
            # Keep all early histories and wet smoothing aligned to the global clock.
            # Only the shared network runs through the long late decay.
            active = False
            for key, (engine, _, gain) in self.engines.items():
                x = signals.get(key)
                side = signals.get((key, 'side'), self._empty)
                if x is not None or len(side):
                    self.remaining[key] = self.early_tails[key]
                    active = True
                elif self.remaining[key] > 0:
                    active = True
                    self.remaining[key] = max(0, self.remaining[key]-n)
                else:
                    # No delayed energy remains. Advance wet smoothing without scanning paths.
                    target = targets_snapshot[key][1][9]
                    engine.knobs[9] = target+(engine.knobs[9]-target)*math.exp(-n/(.035*self.sr))
                    continue
                engine.render(silence if x is None else x, side, out, self._excite,
                              targets_snapshot[key], gain, self.sr)
            if active:
                self.late_remaining = self.tail_samples
            elif self.late_remaining > 0:
                self.late_remaining = max(0, self.late_remaining-n)
            else:
                target = next(iter(targets_snapshot.values()))[1][9]
                self.late.knobs[9] = target+(self.late.knobs[9]-target)*math.exp(-n/(.035*self.sr))
                return out
            self.late._process_prevalidated(self._excite, next(iter(targets_snapshot.values())), 4, scratch)
            out += scratch
            return out
        for key, (engine, _, gain) in self.engines.items():
            x = signals.get(key)
            if x is not None:
                self.remaining[key] = self.tail_samples
            elif self.remaining[key] > 0:
                self.remaining[key] = max(0, self.remaining[key]-n)
                x = silence
            else:
                continue
            engine._process_prevalidated(x, targets_snapshot[key], 0, scratch)
            np.multiply(scratch, gain, out=scratch)
            out += scratch
        return out


class VoicePreview:
    """Single-source VibeVerb monitor; room settings never enter voice banks."""
    def __init__(self, sr, layout, preview_wet=None, *, native=None):
        # Voice editing has no division assignment. Monitor at the midpoint of
        # the first division, rather than favouring one side of the windchest.
        division = layout.divisions[0]
        a, b = layout.get(division+'_c'), layout.get(division+'_cs')
        centre = replace(a, x=(a.x+b.x)/2, y=(a.y+b.y)/2, z=(a.z+b.z)/2)
        monitor = replace(layout, stereo_width=0., zones=tuple(centre if z.id == a.id else z for z in layout.zones))
        self.key = a.id
        from native_engine import requested, NativeZoneBus
        use_native = requested() if native is None else native
        self.bus = (NativeZoneBus if use_native and sr == 48000 else ZoneBus)(sr, monitor, (self.key,))
        self.set_preview_wet(preview_wet)

    def set_preview_wet(self, wet):
        self.bus.set_preview_wet(wet)

    def process_into(self, signal, out, parameters=None):
        if parameters:
            # Drain previous wet energy while monitoring dry; do not excite it.
            self.bus.render({}, out)
            out[:, 0] = signal
            out[:, 1] = signal
        else:
            self.bus.render({self.key: signal}, out)
