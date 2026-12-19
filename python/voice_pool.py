"""Bounded reusable preview engines. Only retired engines return to the GUI."""
from queue import Queue, Empty, Full
import numpy as np
from pipe_geometry import bore_effects
from flue_dsp import oversampling_factor as flue_factor
from organ_reed_numba import oversampling_factor as reed_factor
import math


def compact_delay(engine, kind):
    """Fixed-parameter preview only: reserve all interpolation taps, no clamping."""
    f = engine.freq
    factor = (flue_factor if kind == 'flue' else reed_factor)(f, engine.sr)
    sr = engine.sr * factor
    correction, _, _ = bore_effects(f, engine.boreDiameter, engine.boreTaper,
                                     bool(engine.closed) if kind == 'flue' else False,
                                     engine.lengthRatio, kind == 'reed')
    p = sr / (f * (2 if kind == 'flue' and engine.closed else 1))
    delay = p * engine.lengthRatio + (engine.lengthOffset + correction) * sr / 1000
    if kind == 'flue':
        # Room for the longer jet delay of a lower wind.
        room = 1.5 if engine.character.get('wind_pitch_cents') else 1.
        delay = max(delay, room*(p * engine.jetRatio + engine.jetOffset * sr / 1000))
        size = min(engine.max_delay_capacity, 1 << max(4, math.ceil(max(3., delay)+5).bit_length()))
        if engine.buffers.shape[1] != size:
            engine.buffers = np.zeros((2, size))
    else:
        size = min(engine.max_delay_capacity, 1 << max(4, math.ceil(max(3., delay)+5).bit_length()))
        if len(engine.buffer) != size:
            engine.buffer = np.zeros(size)


class VoicePool:
    def __init__(self, limit=64):
        self.available = {kind: Queue(maxsize=limit//2) for kind in ('flue', 'reed')}

    def acquire(self, kind, factory, sr, seed):
        try:
            engine = self.available[kind].get_nowait()
        except Empty:
            engine = factory(sr=sr, seed=seed, compact=True)
        engine.rng = np.random.default_rng(seed)
        engine._pool_kind = kind
        return engine

    def retire(self, engine):
        kind = getattr(engine, '_pool_kind', None)
        if kind is not None:
            try:
                self.available[kind].put_nowait(engine)
            except Full:
                pass
