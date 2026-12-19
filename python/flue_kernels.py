"""Per-sample biquad and envelope shared by both flue models."""
from numba import njit

# Transposed direct form II biquad; persistent z[i, 0:2] states.
@njit(cache=True, inline='always')
def filter_tick(x, b, a, z, i):
    y = b[i, 0]*x + z[i, 0]
    z[i, 0] = b[i, 1]*x - a[i, 1]*y + z[i, 1]
    z[i, 1] = b[i, 2]*x - a[i, 2]*y
    return y

# Envelope state: level, stage (0..4), previous gate, release step.
@njit(cache=True, inline='always')
def adsr_tick(state, i, gate, sr, attack, decay, sustain, release):
    v, stage, previous, step = state[i]
    if gate and not previous:
        stage = 1
    if not gate and previous:
        stage = 4
        step = v/max(1.0, release*sr)
    if stage == 1:
        v = min(1.0, v+1.0/max(1.0, attack*sr))
        if v >= 1.0:
            stage = 2
    elif stage == 2:
        v = max(sustain, v-(1.0-sustain)/max(1.0, decay*sr))
        if v <= sustain:
            stage = 3
    elif stage == 3:
        v = sustain
    elif stage == 4:
        v = max(0.0, v-step)
        if v <= 0.0:
            stage = 0
    state[i, 0] = v
    state[i, 1] = stage
    state[i, 2] = gate
    state[i, 3] = step
    return v
