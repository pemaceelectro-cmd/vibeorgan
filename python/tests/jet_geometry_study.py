"""Geometry study of the jet-drive flues (docs/jet_drive/07_GEOMETRY.md).

Three families from the factory voices: Gamba (narrow), Principal (medium) and Open Flute
(wide), at C2, C4 and C6. Series A varies only boreDiameter (ratios 0.5 to 2 of the voice's
own diameter) with one common mouth, the Principal's (mouth_width 0.25, cut_up 0.7,
jet_height 0.35): every other parameter stays the voice's. Series B varies the diameter the
same way with each family's own mouth proportions. Both series run with the legacy and the
impedance mouth coupling. The output harmonic trims (harmonic2Gain..harmonic8Gain) are set to
0 dB so that the measurements show the physical model, not the voicing equaliser.

    python tests/jet_geometry_study.py [out_dir]

Writes results.json and results.csv to out_dir (default build/listening/jet_geometry),
demonstration WAV files next to them, and the figures to docs/jet_drive/figures.
"""
import csv
import json
import sys
from pathlib import Path

import numpy as np

from jet_analysis import ROOT, RATE, load_voice, measure, render, run_worker, write_wav

FAMILIES = {'gamba': '14 Gamba', 'principal': '01 Principal', 'flute': '04 Open Flute'}
RATIOS = (.5, .65, .8, 1., 1.25, 1.5, 2.)
NOTES = (36, 60, 84)
COMMON_MOUTH = {'mouth_width': .25, 'cut_up': .7, 'jet_height': .35, 'cut_up_slope': 0.,
                'jet_growth': .5}
COUPLINGS = ('legacy', 'impedance')
FIGURES = ROOT / 'docs' / 'jet_drive' / 'figures'


def configuration(family, midi, ratio, series):
    voice = load_voice(FAMILIES[family])
    names = voice['parameters']
    row = list(voice['values'][midi])
    row[names.index('boreDiameter')] *= ratio
    for h in range(2, 9):
        row[names.index(f'harmonic{h}Gain')] = 0.
    character = dict(voice.get('character', {}))
    if series == 'A':
        character.update(COMMON_MOUTH)
    return voice, row, character


def worker(coupling, out_dir):
    results, sounds = [], {}
    for family in FAMILIES:
        for series in ('A', 'B'):
            for midi in NOTES:
                for ratio in RATIOS:
                    voice, row, character = configuration(family, midi, ratio, series)
                    held, released, _ = render(voice, midi, row, character)
                    m = measure(held, released, 440 * 2 ** ((midi - 69) / 12))
                    m.update(family=family, series=series, midi=midi, ratio=ratio,
                             coupling=coupling,
                             diameter_mm=row[voice['parameters'].index('boreDiameter')])
                    results.append(m)
                    if midi == 60 and series == 'B':
                        sounds[f'{family}_{ratio}'] = np.concatenate([held, released])
    np.savez_compressed(Path(out_dir) / f'sounds_{coupling}.npz', **sounds)
    json.dump(results, sys.stdout)


def demo_wavs(out_dir):
    """Per family at C4 (series B): the seven diameters in a row, raw and RMS-normalised,
    for each coupling; and the legacy/impedance pairs at ratios 0.5, 1 and 2."""
    gap = np.zeros(int(.4 * RATE))
    data = {c: np.load(out_dir / f'sounds_{c}.npz') for c in COUPLINGS}
    for family in FAMILIES:
        for coupling in COUPLINGS:
            notes = [data[coupling][f'{family}_{r}'] for r in RATIOS]
            raw = np.concatenate([np.concatenate([n, gap]) for n in notes])
            scale = .5 / max(np.max(np.abs(raw)), 1e-9)
            write_wav(out_dir / f'{family}_C4_diameters_{coupling}_raw.wav', raw * scale)
            target = np.sqrt(np.mean(np.square(notes[3][RATE:2 * RATE])))
            normalised = [n * target / max(np.sqrt(np.mean(np.square(n[RATE:2 * RATE]))), 1e-12)
                          for n in notes]
            norm = np.concatenate([np.concatenate([n, gap]) for n in normalised])
            write_wav(out_dir / f'{family}_C4_diameters_{coupling}_normalised.wav',
                      norm * .5 / max(np.max(np.abs(norm)), 1e-9))
        pairs = []
        for r in (.5, 1., 2.):
            for coupling in COUPLINGS:
                pairs += [data[coupling][f'{family}_{r}'], gap]
        ab = np.concatenate(pairs)
        write_wav(out_dir / f'{family}_C4_legacy_vs_impedance.wav',
                  ab * .5 / max(np.max(np.abs(ab)), 1e-9))


def figures(results):
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    FIGURES.mkdir(parents=True, exist_ok=True)
    colours = {'gamba': '#c0392b', 'principal': '#2c3e50', 'flute': '#2980b9'}

    def pick(**k):
        return [r for r in results if all(r[a] == b for a, b in k.items())]

    def value(r, key):
        # Mute or unpitched configurations (noise only) are left out of the curves.
        if r['mute'] or r.get('regime') != 1 or r['rms_db'] < -60:
            return np.nan
        return r.get(key, np.nan)

    def series_plot(key, label, name, notes=NOTES):
        fig, axes = plt.subplots(1, len(notes), figsize=(4.2 * len(notes), 3.6), sharey=True)
        for ax, midi in zip(np.atleast_1d(axes), notes):
            for family in FAMILIES:
                for series, style in (('A', '--'), ('B', '-')):
                    rows = sorted(pick(family=family, series=series, midi=midi,
                                       coupling='impedance'), key=lambda r: r['ratio'])
                    ax.plot([r['ratio'] for r in rows], [value(r, key) for r in rows],
                            style, marker='o', ms=3, color=colours[family],
                            label=f'{family} {series}')
            ax.set_xscale('log', base=2)
            ax.set_xticks(RATIOS, [str(r) for r in RATIOS], fontsize=7)
            ax.set_title(f'MIDI {midi}')
            ax.set_xlabel('boreDiameter ratio')
            ax.grid(alpha=.3)
        np.atleast_1d(axes)[0].set_ylabel(label)
        np.atleast_1d(axes)[-1].legend(fontsize=7)
        fig.suptitle(f'{label} (impedance coupling; A common mouth --, B family mouth -)')
        fig.tight_layout()
        fig.savefig(FIGURES / f'geometry_{name}.png', dpi=110)
        plt.close(fig)

    series_plot('centroid_harmonic', 'Centroid (harmonic number)', 'centroid')
    series_plot('slope_db_octave', 'Spectral slope (dB/octave)', 'slope')
    series_plot('rms_db', 'RMS level (dB)', 'level')
    series_plot('attack_periods', 'Attack to -1 dB (periods)', 'attack')
    series_plot('even_to_odd_db', 'Even / odd harmonics (dB)', 'even_odd')
    # Spectra H1..H16 at C4, series B, impedance.
    fig, axes = plt.subplots(1, 3, figsize=(13, 3.8), sharey=True)
    cmap = plt.get_cmap('viridis')
    for ax, family in zip(axes, FAMILIES):
        for i, ratio in enumerate(RATIOS):
            r = pick(family=family, series='B', midi=60, ratio=ratio, coupling='impedance')[0]
            if np.isnan(value(r, 'rms_db')):
                continue
            h = np.array(r.get('harmonics_db', [np.nan] * 16))
            ax.plot(range(1, 17), h - h[0], marker='o', ms=3, color=cmap(i / 6),
                    label=f'x{ratio}')
        ax.set_title(f'{family} C4')
        ax.set_xlabel('harmonic')
        ax.grid(alpha=.3)
    axes[0].set_ylabel('dB re H1')
    axes[-1].legend(fontsize=7)
    fig.suptitle('Harmonics at C4 by diameter (family mouth, impedance coupling)')
    fig.tight_layout()
    fig.savefig(FIGURES / 'geometry_spectra_C4.png', dpi=110)
    plt.close(fig)
    # Legacy versus impedance, centroid and level, series B.
    fig, axes = plt.subplots(1, 2, figsize=(10, 3.6))
    for family in FAMILIES:
        for midi, style in zip(NOTES, (':', '-', '--')):
            new = sorted(pick(family=family, series='B', midi=midi, coupling='impedance'),
                         key=lambda r: r['ratio'])
            old = sorted(pick(family=family, series='B', midi=midi, coupling='legacy'),
                         key=lambda r: r['ratio'])
            x = [r['ratio'] for r in new]
            axes[0].plot(x, [value(a, 'centroid_harmonic') - value(b, 'centroid_harmonic')
                             for a, b in zip(new, old)], style, color=colours[family],
                         label=f'{family} {midi}')
            axes[1].plot(x, [value(a, 'rms_db') - value(b, 'rms_db') for a, b in zip(new, old)],
                         style, color=colours[family])
    for ax, label in zip(axes, ('Centroid change (harmonics)', 'Level change (dB)')):
        ax.set_xscale('log', base=2)
        ax.set_xticks(RATIOS, [str(r) for r in RATIOS], fontsize=7)
        ax.set_xlabel('boreDiameter ratio')
        ax.set_ylabel(label)
        ax.grid(alpha=.3)
        ax.axhline(0, color='k', lw=.6)
    axes[0].legend(fontsize=6, ncol=3)
    fig.suptitle('Impedance minus legacy coupling (family mouth)')
    fig.tight_layout()
    fig.savefig(FIGURES / 'geometry_impedance_vs_legacy.png', dpi=110)
    plt.close(fig)


FIELDS = ('family', 'series', 'midi', 'ratio', 'diameter_mm', 'coupling', 'mute', 'regime',
          'cents', 'rms_db', 'fundamental_to_rest_db', 'even_to_odd_db', 'centroid_hz',
          'centroid_harmonic', 'slope_db_octave', 'attack_ms', 'attack_periods', 'release_ms',
          'pitch_spread_cents', 'level_spread_db', 'peak', 'attack_regimes')


def main(out_dir):
    out_dir.mkdir(parents=True, exist_ok=True)
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(len(COUPLINGS)) as pool:
        parts = list(pool.map(lambda c: run_worker(Path(__file__), c, out_dir), COUPLINGS))
    results = [r for part in parts for r in part]
    (out_dir / 'results.json').write_text(json.dumps(results, indent=1), encoding='utf-8')
    with open(out_dir / 'results.csv', 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(list(FIELDS) + [f'h{k}_db' for k in range(1, 17)])
        for r in results:
            w.writerow([r.get(k, '') for k in FIELDS] + list(r.get('harmonics_db', [''] * 16)))
    figures(results)
    demo_wavs(out_dir)
    print(f'{len(results)} configurations; {out_dir}')


if __name__ == '__main__':
    if sys.argv[1:2] == ['worker']:
        worker(sys.argv[2], sys.argv[3])
    else:
        main(Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build' / 'listening' / 'jet_geometry')
