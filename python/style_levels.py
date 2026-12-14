"""Perceived level of the styled jet-drive voices (docs/jet_drive/JET_DRIVE_REPORT.md, section 6.6).

A tonal style changes the tone of a voice (``tonal_styles.PROFILES``) and therefore its perceived
level. On the original loop, the examples were balanced with that level change. The jet-drive
base voices keep the perceived level of the original voicing (``jet_drive_trims.py``); this tool
does the same for the styled voices: for every flue voice and style, the level change of the
style (styled voice minus base voice, revoice_flues weighting) is measured once on the
original-loop examples of ``REFERENCE_REV`` and stored. ``fit`` then measures the same change on
the current styled jet voices (without correction) and stores, per note, the output gain that
restores it. ``tonal_styles.styled_voice`` applies that gain to jet-drive voices.

Pipeline (from python/), then regenerate the examples (docs/MAINTAINER_GUIDE.md):
    python style_levels.py reference [--workers 8]   # once; reads REFERENCE_REV from git
    python style_levels.py fit [--workers 8]          # after any change of the base voices or styles
"""
import argparse
import subprocess
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

from json_io import write_json_atomic

ROOT = Path(__file__).resolve().parent
STORE = ROOT / 'style_levels.json'
REFERENCE_REV = 'f26283b'   # last commit of the original-loop examples
NOTES = list(range(24, 109, 3))
STYLES = ('classical', 'romantic')
PLAUSIBLE_DB = 6.   # a larger level change of a style is a failed measurement (lowest bass)
OUTLIER_DB = 1.5    # a correction this far from the median of its neighbours is dropped
LIMIT_DB = 3.
_store = None


def _load():
    global _store
    if _store is None:
        _store = __import__('json').loads(STORE.read_text(encoding='utf-8')) if STORE.exists() else {}
    return _store


def correction_db(name, style):
    """Per-note output gain (dB, 128 values) of a styled jet voice, or None."""
    table = _load().get('correction', {}).get(style, {}).get(name)
    if not table:
        return None
    keys = sorted(int(k) for k in table)
    values = [table[str(k)] for k in keys]
    return np.interp(np.arange(128), keys, values)


def _levels(voice):
    """Perceived level (dB) of a voice at the measurement notes, or None per note."""
    from pitch import frequency_status, sounding_freq
    from revoice_flues import analyse
    from bank_io import MODELS
    level = MODELS['flue'].PARAM_INDEX['outputLevel']
    character = dict(voice.character)
    character = character if character.get('jet_drive') else None
    out = {}
    for note in NOTES:
        f = sounding_freq(note, voice.voice_ratio)
        if frequency_status(f) or voice.bank[note][level] <= 0:
            continue
        result = analyse(voice.bank[note], f, character=character)
        if result is not None:
            out[note] = result['loudness']
    return out


def _change(pair):
    name, style, base, styled = pair
    a, b = _levels(base), _levels(styled)
    return name, style, {str(n): round(b[n] - a[n], 3) for n in a if n in b}


def _git_documents():
    """Every flue voice of the examples of REFERENCE_REV, by name (first occurrence)."""
    import json
    from stop_io import Voice
    files = subprocess.run(['git', 'ls-tree', '-r', '--name-only', REFERENCE_REV, 'examples'],
                           capture_output=True, encoding='utf-8', cwd=ROOT.parent, check=True).stdout
    found = {}

    def walk(node):
        if isinstance(node, dict):
            if node.get('type') == 'flue' and 'values' in node and 'register' in node:
                found.setdefault(node['register'], node)
            for value in node.values():
                walk(value)
        elif isinstance(node, list):
            for value in node:
                walk(value)
    for path in files.splitlines():
        if path.endswith(('.organ.json', '.stop.json', '.voice.organ')):
            text = subprocess.run(['git', 'show', f'{REFERENCE_REV}:{path}'], capture_output=True,
                                  cwd=ROOT.parent, check=True).stdout.decode('utf-8-sig')
            walk(json.loads(text))
    return {name: Voice.from_data(data, name) for name, data in found.items()}


def _derived():
    from catalogue_additions import DERIVED as ADDITIONS
    from catalogue_voicing import DERIVED
    return DERIVED + ADDITIONS


def _old_derived(old):
    """Unstyled derived catalogue voices missing from the reference examples, rebuilt from
    their reference parent as catalogue_voicing.extend_voices builds them (bank only)."""
    from bank_io import MODELS, encode_bank
    from export_presets import native_references
    from harmonic_voicing import VOICING_NAMES, VOICING_TOOL_DB
    from stop_io import Voice
    for name, parent, octaves, _, eq in _derived():
        if name in old or parent not in old or old[parent].kind != 'flue':
            continue
        v = old[parent]
        bank = v.bank[np.clip(np.arange(128) + 12 * octaves, 0, 127)].copy()
        cols = [MODELS['flue'].PARAM_INDEX[p] for p in VOICING_NAMES]
        bank[:, cols] = np.clip(bank[:, cols] + np.array(eq), -VOICING_TOOL_DB, VOICING_TOOL_DB)
        ratio = v.voice_ratio * 2 ** octaves
        old[name] = Voice.from_data(encode_bank(('flue', name), bank, native_references(ratio), ratio, {}), name)


def current_voices():
    """The unstyled voices the example organs are built from (export_organs)."""
    from catalogue_additions import DERIVED as ADDITIONS
    from catalogue_voicing import extend_voices
    from stop_io import load_voice
    voices = {v.name: v for v in map(load_voice, sorted((ROOT.parent / 'examples' / 'voices').glob('*.voice.organ')))}
    extend_voices(voices)
    extend_voices(voices, ADDITIONS)
    return voices


def reference(workers):
    """Level change of each style on the original-loop examples of REFERENCE_REV."""
    old = _git_documents()
    _old_derived(old)
    pairs = []
    for style in STYLES:
        suffix = f' [{style.title()}]'
        for styled_name, styled in old.items():
            name = styled_name[:-len(suffix)]
            if styled_name.endswith(suffix) and name in old:
                pairs.append((name, style, old[name], styled))
    store = dict(_load())
    store['reference_rev'] = REFERENCE_REV
    store['reference'] = {style: {} for style in STYLES}
    with ProcessPoolExecutor(max_workers=workers) as pool:
        for name, style, change in pool.map(_change, pairs):
            store['reference'][style][name] = change
    write_json_atomic(STORE, store, final_newline=True)
    print(f'reference: {len(pairs)} styled flue voices')


def _robust(gain):
    """Drop isolated measurement failures, then bound the corrections."""
    keys = sorted(gain, key=int)
    kept = {}
    for i, k in enumerate(keys):
        near = [gain[j] for j in keys[max(0, i - 2):i + 3]]
        if abs(gain[k] - float(np.median(near))) <= OUTLIER_DB:
            kept[k] = round(min(max(gain[k], -LIMIT_DB), LIMIT_DB), 3)
    return kept


def fit(workers):
    """Output gain restoring the reference level change of each styled jet voice."""
    from tonal_styles import styled_voice, uses_jet
    store = dict(_load())
    voices = current_voices().values()
    pairs = [(v.name, style, v, styled_voice(v, style, level_fit=False))
             for v in voices if v.kind == 'flue' and uses_jet(v)
             for style in STYLES if v.name in store['reference'][style]]
    store['correction'] = {style: {} for style in STYLES}
    worst = 0.
    with ProcessPoolExecutor(max_workers=workers) as pool:
        for name, style, change in pool.map(_change, pairs):
            wanted = store['reference'][style][name]
            gain = _robust({n: wanted[n] - change[n] for n in change if n in wanted
                            and abs(wanted[n]) <= PLAUSIBLE_DB and abs(change[n]) <= PLAUSIBLE_DB})
            store['correction'][style][name] = gain
            if gain:
                worst = max(worst, max(abs(g) for g in gain.values()))
                print(f'{name:22} {style:9} median {np.median(list(gain.values())):+5.2f} dB, '
                      f'range {min(gain.values()):+5.2f} to {max(gain.values()):+5.2f}', flush=True)
    write_json_atomic(STORE, store, final_newline=True)
    print(f'fit: {len(pairs)} styled jet voices, largest correction {worst:.2f} dB')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('command', choices=('reference', 'fit'))
    parser.add_argument('--workers', type=int, default=4)
    args = parser.parse_args()
    (reference if args.command == 'reference' else fit)(args.workers)


if __name__ == '__main__':
    main()
