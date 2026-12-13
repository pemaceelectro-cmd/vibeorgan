"""Linearised feedback loop of a jet-drive flue pipe (docs/jet_drive/03_TRANSIENTS.md).

The coefficients are the compiled ones of the native kernel (NativePipe.jet_coefficients),
so the analysis is the small-signal model of PipeModel.h jetFlue around a held jet speed u
(foot pressure p = u^2). With e = exp(-s / fs) one internal sample of delay:

    L(s) = sign * att * H_loss(e) * exp(-s * bore / fs) * (z - Y + G) / (z + Y - G)
    Y = mass * (1 - e)                                    window inertance
    G = source * amp * N0 * (1 - e) * LP(e, u) * exp(-s * D(u) / fs) * u / max(u, .05)
    LP = l / (1 - (1 - l) e), l = band u / (1 + band u);  D(u) = 1 / (crossing * u)
    N0 = 1 - tanh(offset)^2 (slope of the jet profile at rest), sign = +1 open, -1 stopped

A mode is a root s = sigma + j omega of 1 - L(s) = 0: it grows as exp(sigma t). With G = 0
the roots are the passive resonances of the resonator (the eigenmodes); the regime's
harmonics are multiples of the fundamental and differ from them by the inharmonicity.
"""
import cmath
import math

import numpy as np


def _parts(c, s, u):
    fs = c['fs']
    e = cmath.exp(-s / fs)
    loss = (c['b0'] + c['b1'] * e + c['b2'] * e * e) / (1 + c['a1'] * e + c['a2'] * e * e)
    y = c['mass'] * (1 - e)
    g = 0j
    if u > 0:
        w = c['band'] * u
        lp = w / (1 + w)
        delay = max(1 / (c['crossing'] * u), 3.)
        n0 = 1 - math.tanh(c['offset']) ** 2
        g = (c['source'] * c['amp'] * n0 * (1 - e) * lp / (1 - (1 - lp) * e)
             * cmath.exp(-s * delay / fs) * u / max(u, .05))
    sign = -1. if c['closed'] > .5 else 1.
    return sign * c['attenuation'] * loss * cmath.exp(-s * c['bore'] / fs), y, g


def loop_gain(c, s, u):
    """L(s) at jet speed u (u = 0: passive resonator, the mouth reflection only)."""
    bore, y, g = _parts(c, s, u)
    return bore * (c['z'] - y + g) / (c['z'] + y - g)


def mode_numbers(c, count=5):
    """Nominal mode frequency ratios: 1, 2, 3... open; 1, 3, 5... stopped."""
    return [(2 * k - 1) if c['closed'] > .5 else k for k in range(1, count + 1)]


def root(c, u, guess, steps=60, band=None):
    """Newton iteration on 1 - L(s) from a complex guess (rad/s); None if it leaves the
    angular-frequency band (lo, hi) or does not converge."""
    s = complex(guess)
    for _ in range(steps):
        f = 1 - loop_gain(c, s, u)
        h = 1e-6 * max(1., abs(s))
        d = ((1 - loop_gain(c, s + h, u)) - f) / h
        if d == 0 or not cmath.isfinite(d):
            return None
        step = f / d
        limit = .02 * abs(guess)
        if abs(step) > limit:
            step *= limit / abs(step)
        s -= step
        if band and not band[0] < s.imag < band[1]:
            return None
        if abs(step) < 1e-10 * abs(s):
            return s if abs(1 - loop_gain(c, s, u)) < 1e-6 else None
    return None


def band_root(c, u, centre, half, seeds=9):
    """Least damped root whose frequency lies within centre +/- half (rad/s): several
    seeds across the band, so a jump to a neighbouring family cannot go unnoticed."""
    band = (centre - half, centre + half)
    best = None
    for k in range(seeds):
        w = centre + half * (2 * k / (seeds - 1) - 1) * .9
        for sigma in (0., -.02 * centre / (2 * math.pi)):
            r = root(c, u, complex(sigma, w), band=band)
            if r is not None and (best is None or r.real > best.real):
                best = r
    return best


def modes(c, u_values, count=5):
    """Per mode: passive resonance (Hz, Q), and for each u the growth rate (1/s) and
    frequency (Hz) of the least damped root in the band of the mode (+/- half the mode
    spacing), with the loop gain and phase at the passive resonance."""
    out = []
    f0 = c['freq']
    spacing = 2 * math.pi * f0 * (2 if c['closed'] > .5 else 1)
    for n in mode_numbers(c, count):
        if n * f0 >= .45 * c['fs']:
            continue
        centre = 2 * math.pi * n * f0
        passive = band_root(c, 0, centre, spacing / 2) or complex(float('nan'), centre)
        q = abs(passive.imag) / (2 * abs(passive.real)) if passive.real else float('inf')
        track = []
        for u in u_values:
            s = band_root(c, u, passive.imag if math.isfinite(passive.real) else centre, spacing / 2)
            s = s if s is not None else complex(float('nan'), float('nan'))
            lg = loop_gain(c, 1j * passive.imag, u)
            track.append(dict(u=float(u), sigma=s.real, freq=s.imag / (2 * math.pi),
                              gain=abs(lg), phase=cmath.phase(lg)))
        out.append(dict(mode=n, resonance=passive.imag / (2 * math.pi), q=q,
                        decay=passive.real, track=track))
    return out


def growth_db_per_period(sigma, f0):
    """Growth in dB per period of the fundamental."""
    return 20 / math.log(10) * sigma / f0


def fastest(mode_table, index):
    """Mode number with the largest growth rate at u_values[index]."""
    best = max(mode_table, key=lambda m: m['track'][index]['sigma'])
    return best['mode'], best['track'][index]['sigma']


def along(c, u_series, count=5):
    """Growth rates of each mode along a sampled jet-speed history (quasi-static)."""
    u_series = np.asarray(u_series, dtype=float)
    grid = np.linspace(0, max(1.5, float(u_series.max()) + .05), 61)
    table = modes(c, grid, count)
    rates = {}
    for m in table:
        sig = np.array([t['sigma'] for t in m['track']])
        ok = np.isfinite(sig)
        rates[m['mode']] = np.interp(u_series, grid[ok], sig[ok]) if ok.any() else np.full(len(u_series), np.nan)
    return rates, table
