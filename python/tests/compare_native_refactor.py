"""Compare a previous and current native build without relying on stored audio.

Example from the root:
  python python/tests/compare_native_refactor.py --before /tmp/before --after /tmp/after
Both folders must contain Release core builds of the respective revisions.
"""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'python'))


def executable(build, name):
    for folder in (build, build / 'Release'):
        for suffix in ('', '.exe'):
            path = folder / (name + suffix)
            if path.is_file():
                return path
    raise FileNotFoundError(name)


def library_path(build):
    for folder in (build, build / 'Release'):
        for name in ('vibeorgan_native.dll', 'libvibeorgan_native.so', 'libvibeorgan_native.dylib'):
            path = folder / name
            if path.is_file():
                return path
    raise FileNotFoundError('vibeorgan_native')


def compiled_digest(build, document):
    data = subprocess.check_output([str(executable(build, 'organ_compile_test')),
                                    '48000', str(document)])
    return hashlib.sha256(data).hexdigest()


def collect_audio(destination):
    from bank_io import load_factory_catalog
    from native_engine import NativePipe, NativeEngine, NativeZoneBus
    from organ_model import Organ
    from organ_layout import default_layout
    from pitch import sounding_freq, playable_notes
    from wind_supply import default_wind

    result = {}
    banks, ratios, _ = load_factory_catalog()
    for kind, name in [('flue', 'Principal'), ('flue', 'Bourdon'), ('reed', 'Trompette')]:
        key = (kind, name)
        if key not in banks:
            if kind == 'flue' and name == 'Bourdon':
                key = next(k for k in banks if k[0] == 'flue' and 'bourdon' in k[1].lower())
            else:
                raise KeyError(key)
        for note in (36, 69, 96):
            if note not in playable_notes(ratios[key], 48000):
                continue
            with NativePipe(kind, banks[key][note], sounding_freq(note, ratios[key]), 42) as pipe:
                pipe.gate = True
                attack = pipe.process(8192)
                varied = pipe.process_into(np.empty(8192), np.linspace(.97, 1.01, 8192))
                pipe.gate = False
                release = pipe.process(16384)
                result[f'{kind}_{name}_{note}'] = np.concatenate((attack, varied, release))
    path = next((ROOT / 'examples/organs').glob('02 *.organ.json'))
    for rate, a4, temperament, workers, wind in ((48000, 440., 0, 1, False),
        (48000, 415., 0, 1, True), (44100, 440., 2, 1, True),
        (48000, 440., 0, 4, True)):
        organ = Organ.load(path)
        if wind:
            organ.wind_supply = default_wind(organ.layout.divisions)
            organ.wind_supply['enabled'] = True
        for entry in organ.registration:
            entry.enabled = True
        with NativeEngine(organ, rate, workers) as engine:
            assert engine.call('tuning', a4, temperament)
            engine.call('width', 85.)
            engine.call('wet', -6.)
            engine.call('gain', -12.)
            for i in engine.divisions.values():
                engine.call('trem', i, 5., .04)
            keys = [(d, n) for d in engine.divisions.values() for n in (48, 52, 55, 60)]
            for d, n in keys:
                engine.call('note', d, n, 1)
            blocks = [engine.render(128) for _ in range(32)]
            for d, n in keys:
                engine.call('note', d, n, 0)
            blocks.extend(engine.render(256) for _ in range(48))
            result[f'organ_{rate}_{a4}_{temperament}_{workers}_{wind}'] = np.concatenate(blocks)
    layout = default_layout()
    bus = NativeZoneBus(48000, layout, ('great_c', 'great_cs'), True)
    signal = np.zeros(8192)
    signal[0] = 1.
    output = np.empty((len(signal), 2))
    bus.render({'great_c': signal, ('great_c', 'side'): signal * .25}, output)
    result['room_monitor'] = output.copy()
    np.savez(destination, **result)


def compare(before, after):
    documents = sorted((ROOT / 'examples/organs').rglob('*.organ.json'))
    for document in documents:
        if compiled_digest(before, document) != compiled_digest(after, document):
            raise AssertionError(f'Native bank changed: {document.name}')
    print(f'PASS: {len(documents)} native banks byte-identical', flush=True)
    with tempfile.TemporaryDirectory() as tmp:
        files = [Path(tmp) / 'before.npz', Path(tmp) / 'after.npz']
        for build, path in zip((before, after), files):
            env = dict(os.environ, VIBEORGAN_NATIVE_LIBRARY=str(library_path(build)), VIBEORGAN_NATIVE='1')
            subprocess.run([sys.executable, __file__, '--collect', str(path)], env=env, check=True)
        with np.load(files[0]) as old, np.load(files[1]) as new:
            assert set(old.files) == set(new.files)
            for name in old.files:
                assert np.isfinite(old[name]).all() and np.isfinite(new[name]).all(), name
                np.testing.assert_array_equal(new[name], old[name], err_msg=name)
                print(f'PASS: {name}, {old[name].size} identical values', flush=True)
            print(f'PASS: {len(old.files)} signal comparisons, {sum(old[x].size for x in old.files)} values', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--before', type=Path)
    parser.add_argument('--after', type=Path)
    parser.add_argument('--collect', type=Path)
    args = parser.parse_args()
    if args.collect:
        collect_audio(args.collect)
    else:
        if not (args.before and args.after):
            parser.error('--before and --after are required')
        compare(args.before.resolve(), args.after.resolve())
