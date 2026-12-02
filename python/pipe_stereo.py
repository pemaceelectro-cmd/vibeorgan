"""Deterministic windchest placement and centre-normalized equal-power gains."""
import math

LAYOUTS = ('Centered', 'Chromatic', 'Reverse chromatic', 'C / C-sharp sides',
           'Symmetrical', 'Custom')


def position_angle(zone, note, compass, rank):
    if zone.pipe_layout == 'Centered':
        return 0.
    lo, hi = compass
    t = max(0., min(1., (note - lo) / max(1, hi - lo)))
    mode = zone.pipe_layout
    if mode == 'Chromatic':
        position = 2*t-1
    elif mode == 'Reverse chromatic':
        position = 1-2*t
    elif mode == 'C / C-sharp sides':
        position = (1 if note % 2 else -1)*(.15+.65*(1-t))
    elif mode == 'Symmetrical':
        position = (1 if note % 2 else -1)*(.15+.65*t)
    else:
        position = zone.pipe_positions[note] if zone.pipe_positions else 0.
    if rank < len(zone.rank_offsets):
        position += zone.rank_offsets[rank]
    return max(-1., min(1., position))*math.pi/4


def gains(angle):
    # Decoding M+S and M-S yields sqrt(2) times the conventional gains.
    # The centre is unity on each existing zone path, preserving legacy gain.
    return math.cos(angle), -math.sin(angle)


_PAN_STEPS = 4096
_SINE = tuple(math.sin(i*math.pi/(2*_PAN_STEPS)) for i in range(_PAN_STEPS+1))


def realtime_gains(angle):
    index = abs(angle)*(2*_PAN_STEPS/math.pi)
    i = int(index)
    t = index-i
    j = _PAN_STEPS-i
    sine = _SINE[i]+t*(_SINE[i+1]-_SINE[i])
    cosine = _SINE[j]+t*(_SINE[j-1]-_SINE[j])
    return cosine, -sine if angle > 0 else sine

