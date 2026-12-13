"""Offline transient analysis of the jet-drive flue model (docs/jet_drive/03_TRANSIENTS.md).

For one pipe and one setting it renders a dry note with the kernel probe and measures, during
the attack:
- the amplitude of the first five partials (complex demodulation at k f0, two box filters of
  one period: time resolution about one period, -6 dB half-width about f0 / 2, so that
  neighbouring harmonics are rejected; times are centred, uncertainty +/- half a period);
- their instantaneous frequency (phase derivative of the demodulated partial), compared with
  the harmonic k f and with the passive resonance of mode k (resonator eigenmode);
- initial growth rates (dB per period, line fit between 30 and 6 dB below the held level,
  above the noise floor);
- H2/H1 and H3/H1 over time, temporary dominance and its duration;
- foot pressure, jet velocity, convection delay and labium deflection (probe);
- the settling time of the fundamental (last time it leaves +/- 1 dB of its held level);
- the linear growth rate of each mode along the measured jet speed (jet_drive_loop).

    python jet_drive_transients.py --voice "01 Principal" --note 60 [--set cut_up=0.9 ...]
        [--style classical] [--plot fig.png] [--wav out.wav] [--old]
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np

import jet_drive_loop as loop
from bank_io import MODELS
from native_pipe import NativePipe
from pitch import sounding_freq
from stop_io import load_voice
from tonal_styles import voiced_speech

ROOT = Path(__file__).resolve().parent.parent
SR = 48000
IX = MODELS['flue'].PARAM_INDEX
HOLD, RELEASE = 1.6, .4


def pipe_setting(voice_file, note, sets=None, style='base', jet=True, row_sets=None):
    voice = load_voice(ROOT / f'examples/voices/{voice_file}.voice.organ')
    bank = voice.bank if style == 'base' else voiced_speech(voice.bank, style, jet)
    row = np.array(bank[note], dtype=float)
    for key, value in (row_sets or {}).items():
        row[IX[key]] = value
    character = dict(voice.character, jet_drive=1 if jet else 0, **(sets or {}))
    return row, sounding_freq(note, voice.voice_ratio), character


def render(row, f, character, hold=HOLD, release=RELEASE, seed=3, wind=None):
    pipe = NativePipe('flue', row, f, seed=seed, character=character)
    coefficients = pipe.jet_coefficients()
    pipe.gate = True
    n = int(hold * SR)
    x1, p1 = pipe.process_probe(n, None if wind is None else wind[:n])
    pipe.gate = False
    x2, p2 = pipe.process_probe(int(release * SR))
    pipe.close()
    return np.concatenate([x1, x2]), np.concatenate([p1, p2]), coefficients


def demodulate(x, freq, f0):
    """Complex amplitude of the component near freq (box filters of one period of f0)."""
    t = np.arange(len(x)) / SR
    n = max(8, int(round(SR / f0)))
    k = np.ones(n) / n
    return 2 * np.convolve(np.convolve(x * np.exp(-2j * np.pi * freq * t), k, 'same'), k, 'same')


def analyse(x, probe, f, closed, coefficients=None, hold=HOLD):
    held = slice(int((hold - .35) * SR), int((hold - .05) * SR))
    period_ms = 1000 / f
    out = dict(freq=f, closed=closed, period_ms=period_ms, partials={})
    envs = {}
    for k in range(1, 6):
        if k * f >= .45 * SR:
            continue
        z = demodulate(x, k * f, f)
        env = np.abs(z)
        level = float(np.median(env[held]))
        envs[k] = env
        db = 20 * np.log10(np.maximum(env, 1e-12) / max(level, 1e-12))
        head = db[:int(hold * SR)]
        noise = float(np.median(db[:max(8, int(SR / f))]))
        times = {p: next((1000 * i / SR for i in np.flatnonzero(head >= 20 * math.log10(p / 100))[:1]),
                         None) for p in (10, 50, 90)}
        # Growth: fit between max(-30 dB, noise + 6 dB) and -6 dB re the held level.
        lo = max(-30., noise + 6)
        first = np.flatnonzero(head >= lo)
        growth = None
        if len(first) and lo < -8:
            i0 = first[0]
            above = np.flatnonzero(head[i0:] >= -6)
            if len(above) and above[0] > 2:
                seg = slice(i0, i0 + above[0])
                tt = np.arange(seg.start, seg.stop) / SR
                slope = np.polyfit(tt, head[seg], 1)[0]
                growth = float(slope / f)  # dB per period of the fundamental
        # Instantaneous frequency (Hz) once the partial is within 20 dB of its level.
        phase = np.unwrap(np.angle(z))
        inst = k * f + np.gradient(phase) * SR / (2 * np.pi)
        valid = head > -20
        out['partials'][f'H{k}'] = dict(
            held_db=20 * math.log10(max(level, 1e-12)), t10=times[10], t50=times[50],
            t90=times[90], peak_db=float(head[:int(.5 * SR)].max()),
            growth_db_per_period=growth, noise_db=noise,
            freq_early=float(np.median(inst[:int(hold * SR)][valid][:int(.03 * SR)])) if valid.any() else None,
            freq_held=float(np.median(inst[held])))
    h1 = envs[1]
    # Settling: last time H1 leaves +/- 1 dB of its held level before the release.
    db1 = 20 * np.log10(np.maximum(h1[:int(hold * SR)], 1e-12) / np.median(h1[held]))
    outside = np.flatnonzero(np.abs(db1[:held.start]) > 1)
    out['settle_ms'] = 1000 * (outside[-1] + 1) / SR if len(outside) else 0.
    attack = slice(0, held.start)
    for k in (2, 3):
        if k in envs:
            ratio = 20 * np.log10(np.maximum(envs[k][attack], 1e-12) / np.maximum(h1[attack], 1e-12))
            # Dominance only counts where the partial is a tone, not attack noise: above
            # -20 dB re the held H1 (the chiff reaches about -23 dB in the H2 band).
            audible = envs[k][attack] > .1 * np.median(h1[held])
            dom = (ratio > 0) & audible
            out[f'H{k}_over_H1_max_db'] = float(ratio[audible].max()) if audible.any() else None
            out[f'H{k}_dominates_ms'] = 1000 * dom.sum() / SR
            out[f'H{k}_over_H1_held_db'] = float(20 * math.log10(np.median(envs[k][held]) / np.median(h1[held])))
    k = 3 if closed else 2
    t1 = out['partials']['H1']['t50']
    out['next_mode'] = k
    # Lead of the next mode: first times at which H1 and Hk reach -20 dB re the held H1
    # (a fixed threshold, so a weak held Hk does not count its noise as an early start).
    def reach(env):
        hit = np.flatnonzero(env[:held.start] >= .1 * np.median(h1[held]))
        return 1000 * hit[0] / SR if len(hit) else None
    r1, rk = reach(h1), reach(envs[k]) if k in envs else None
    out['lead_periods'] = (r1 - rk) / period_ms if r1 is not None and rk is not None else None
    if probe is not None and coefficients:
        p = probe[:int(hold * SR)]
        t50 = int((t1 or 0) * SR / 1000)
        out['probe'] = dict(foot_peak=float(p[:, 0].max()), foot_held=float(np.median(probe[held, 0])),
                            u_peak=float(p[:, 1].max()),
                            delay_held_periods=float(np.median(probe[held, 2])) / period_ms,
                            delay_at_t50_periods=float(p[min(t50, len(p) - 1), 2]) / period_ms,
                            deflection_held_rms=float(np.std(probe[held, 3])))
        # Linear growth rates along the measured jet speed, sampled every period.
        step = max(1, int(SR / f))
        rates, table = loop.along(coefficients, p[::step, 1])
        out['passive_modes'] = [dict(mode=m['mode'], resonance_hz=m['resonance'], q=m['q'])
                                for m in table]
        out['linear_fastest'] = {
            f'mode {n}': float(np.max(r)) / f * 20 / math.log(10) for n, r in rates.items()}
        out['_rates'] = (np.arange(0, len(p), step) / SR, rates)
        out['_probe'] = probe
    out['_envs'] = envs
    return out


def summary(a):
    p = a['partials']
    line = (f"H1 t50 {p['H1']['t50'] or float('nan'):7.1f} ms ({(p['H1']['t50'] or 0) / a['period_ms']:5.1f} T) "
            f"settle {a['settle_ms']:6.0f} ms  lead H{a['next_mode']} {a['lead_periods'] if a['lead_periods'] is not None else float('nan'):+5.1f} T  "
            f"H2/H1 max {a.get('H2_over_H1_max_db') or float('nan'):+5.1f} dB ({a.get('H2_dominates_ms', 0):4.0f} ms)  "
            f"H3/H1 max {a.get('H3_over_H1_max_db') or float('nan'):+5.1f} dB ({a.get('H3_dominates_ms', 0):4.0f} ms)  "
            f"growth H1 {p['H1']['growth_db_per_period'] or float('nan'):5.2f} "
            f"H{a['next_mode']} {p.get('H%d' % a['next_mode'], {}).get('growth_db_per_period') or float('nan'):5.2f} dB/T")
    return line


def plot(results, path, title='', hold=HOLD):
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    fig, axes = plt.subplots(4, 1, figsize=(9, 11), sharex=True)
    for label, a in results:
        t = np.arange(len(a['_envs'][1])) / SR * 1000
        ref = np.median(a['_envs'][1][int((hold - .35) * SR):int((hold - .05) * SR)])
        for k, style in ((1, '-'), (2, '--'), (3, ':')):
            if k in a['_envs']:
                axes[0].plot(t, 20 * np.log10(np.maximum(a['_envs'][k], 1e-9) / ref), style,
                             label=f'{label} H{k}')
        for k, style in ((2, '--'), (3, ':')):
            if k in a['_envs']:
                axes[1].plot(t, 20 * np.log10(np.maximum(a['_envs'][k], 1e-9) /
                                              np.maximum(a['_envs'][1], 1e-9)), style, label=f'{label} H{k}/H1')
        if '_probe' in a:
            pr = a['_probe']
            tp = np.arange(len(pr)) / SR * 1000
            axes[2].plot(tp, pr[:, 1], label=f'{label} u (jet speed)')
            axes[2].plot(tp, pr[:, 2] / a['period_ms'], '--', label=f'{label} delay / T')
            tr, rates = a['_rates']
            for n, r in rates.items():
                if n <= 3:
                    axes[3].plot(tr * 1000, r / a['freq'] * 20 / math.log(10), label=f'{label} mode {n}')
    axes[0].set_ylim(-60, 10)
    axes[0].set_ylabel('partial (dB re held H1)')
    axes[1].set_ylim(-40, 15)
    axes[1].axhline(0, color='k', lw=.5)
    axes[1].set_ylabel('ratio (dB)')
    axes[2].set_ylabel('u, delay / T')
    axes[2].set_ylim(0, 1.6)
    axes[3].set_ylabel('linear growth (dB / period)')
    axes[3].axhline(0, color='k', lw=.5)
    axes[3].set_xlabel('time (ms)')
    axes[3].set_xlim(0, min(400, 1000 * hold))
    for ax in axes:
        ax.legend(fontsize=6, ncol=3)
        ax.grid(alpha=.3)
    fig.suptitle(title, fontsize=9)
    fig.tight_layout()
    fig.savefig(path, dpi=110)
    plt.close(fig)


def write_wav(path, x):
    import wave
    y = np.clip(x, -1, 1 - 2 ** -23)
    q = np.round(y * (1 << 23)).astype(np.int32)
    b = np.stack([q & 255, (q >> 8) & 255, (q >> 16) & 255], 1).astype(np.uint8)
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(3)
        w.setframerate(SR)
        w.writeframes(b.tobytes())


def clean(a):
    return {k: v for k, v in a.items() if not k.startswith('_')}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--voice', default='01 Principal')
    ap.add_argument('--note', type=int, default=60)
    ap.add_argument('--style', default='base')
    ap.add_argument('--set', nargs='*', default=[], help='character fields, key=value')
    ap.add_argument('--row', nargs='*', default=[], help='bank parameters, key=value')
    ap.add_argument('--old', action='store_true', help='original loop (jet_drive = 0)')
    ap.add_argument('--plot')
    ap.add_argument('--wav')
    ap.add_argument('--json', action='store_true')
    args = ap.parse_args()
    sets = {k: float(v) for k, v in (s.split('=') for s in args.set)}
    rows = {k: float(v) for k, v in (s.split('=') for s in args.row)}
    row, f, character = pipe_setting(args.voice, args.note, sets, args.style, not args.old, rows)
    x, probe, c = render(row, f, character)
    a = analyse(x, probe if c else None, f, row[IX['closed']] > .5, c)
    print(summary(a))
    if args.json:
        print(json.dumps(clean(a), indent=1, default=float))
    if args.plot:
        plot([(args.voice, a)], args.plot, f'{args.voice} MIDI {args.note}')
    if args.wav:
        write_wav(args.wav, x)


if __name__ == '__main__':
    main()
