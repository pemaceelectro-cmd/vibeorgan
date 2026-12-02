"""Pitch measurement and waveform display; independent of playback lifecycle."""
import math

import numpy as np

from engine_utils import SAMPLE_RATE as SR


def stable_pitch(history, level, target, estimate):
    """Reject estimates whose two half-windows disagree by over five cents."""
    half = len(history) // 2
    signal = (history / level) * .5 if level > 0 else history
    a = estimate(signal[:half], SR, target > 2000.)
    b = estimate(signal[half:], SR, target > 2000.)
    if a is not None and b is not None and abs(1200 * math.log2(a / b)) <= 5:
        return estimate(signal, SR, target > 2000.)
    return None


def waveform_window(history, measured, target):
    """Select three periods with a rising dry-signal zero-crossing trigger."""
    f = measured
    locked = f is not None and np.isfinite(f) and f > 0
    if not locked:
        f = target
    period = SR / f
    span = min(3 * period, len(history) - 2)
    centered = history - np.mean(history)
    crossings = np.flatnonzero((centered[:-1] <= 0) & (centered[1:] > 0))
    crossings = crossings[crossings + span + 2 < len(history)]
    if len(crossings) and locked:
        recent = crossings[crossings >= crossings[-1] - period]
        k = int(recent[np.argmax(centered[recent + 1] - centered[recent])])
        start = k - centered[k] / (centered[k + 1] - centered[k])
    else:
        start = max(0., len(history) - 1 - span)
        locked = False
    return f, locked, start, span


def draw_waveform(c, info, history, stereo_history, measured, target, mode, normalized):
    """Draw the selected channels on a canvas; never modify the audio buffers."""
    c.delete('all')
    w, h = c.winfo_width(), c.winfo_height()
    if w < 60 or h < 50:
        return
    x = history
    f, locked, start, span = waveform_window(x, measured, target)
    left, right, top, bottom = 48, w-12, 12, h-25
    # Use native sample positions for all channels, with a common dry trigger.
    indices = np.arange(int(np.ceil(start)), int(np.floor(start + span)) + 1)
    if mode == 'Dry':
        traces = [(x[indices], '#eeeeee', 'Dry')]
    else:
        traces = []
        if mode in ('Wet / Left', 'Wet / Stereo'):
            traces.append((stereo_history[indices, 0], '#eeeeee', 'L'))
        if mode in ('Wet / Right', 'Wet / Stereo'):
            traces.append((stereo_history[indices, 1], '#b3b3b3', 'R'))
    peak = max(float(np.max(np.abs(y))) for y, _, _ in traces)
    if not np.isfinite(peak):
        info.configure(text='Invalid waveform')
        return
    # One common scale for all visible channels preserves stereo balance.
    # The zero-signal fallback avoids division by zero, without boosting noise
    # from a channel that is exactly silent. Never modify the audio buffers.
    scale = peak if normalized and peak > 0.0 else max(1.0, peak)
    axis_scale = 1.0 if normalized else scale
    for fraction in np.linspace(-1., 1., 5):
        amp = fraction * axis_scale
        py = top + (1-fraction)*(bottom-top)/2
        c.create_line(left, py, right, py, fill='#626262' if amp == 0 else '#353535')
        c.create_text(left-6, py, text=f'{amp:.2g}', anchor='e', fill='#c0c0c0')
    for i in range(4):
        px = left + i*(right-left)/3
        c.create_line(px, top, px, bottom, fill='#414141', dash=(3, 4))
        c.create_text(px, bottom+10, text=f'{1000*i*span/(3*SR):.3f}', fill='#c0c0c0', anchor='n')
    px = left + (indices-start)/span*(right-left)
    for y, color, label in traces:
        py = top + (1-y/scale)*(bottom-top)/2
        c.create_line(*np.column_stack((px, py)).ravel().tolist(), fill=color, width=1,
                      dash=(4, 3) if label == 'R' and len(traces) == 2 else ())
    peak_db = 20*math.log10(peak) if peak > 0 else -math.inf
    scaling = 'Normalized' if normalized else 'Absolute'
    pitch_label = f'{f:.2f} Hz (dry pitch)' if locked else 'Unlocked — display span only'
    info.configure(text=f'{mode} | {pitch_label} | {scaling} | actual peak: {peak_db:.1f} dBFS' + (' | L: solid, R: dashed' if len(traces) == 2 else ''))
