"""Optional developer test: compare native coefficients to the Python reference.
Usage: python python/tests/compare_native_coefficients.py <organ_compile_test> <organ.json> [--rate 48000]
No Python dependency is needed by the native executable itself.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile
import numpy as np
from scipy.signal import sosfreqz
from reference_compile_organ import export_bank, Organ


def parse(path):
    it = iter(Path(path).read_text(encoding='ascii').split())
    def take(n):
        return np.array([float(next(it)) for _ in range(n)])
    version = next(it)
    assert version in ('ORGAN_NATIVE_1', 'ORGAN_NATIVE_2', 'ORGAN_NATIVE_3', 'ORGAN_NATIVE_5',
                       'ORGAN_NATIVE_6', 'ORGAN_NATIVE_7', 'ORGAN_NATIVE_8')
    character = version in ('ORGAN_NATIVE_5', 'ORGAN_NATIVE_6', 'ORGAN_NATIVE_7', 'ORGAN_NATIVE_8')
    chests = version == 'ORGAN_NATIVE_8'
    jet_drive = chests or version == 'ORGAN_NATIVE_7'
    if character:
        assert next(it) == '0', 'wind-model banks are not supported by this comparison'
    spatial = character or version == 'ORGAN_NATIVE_3'
    sr = int(next(it))
    if version != 'ORGAN_NATIVE_1':
        output_rate = int(next(it))
        assert 44100 <= output_rate <= 192000
    nd, nz, ns, np_ = map(int, [next(it) for _ in range(4)])
    meta = [sr, nd, nz, ns, np_, next(it), *take(1)]
    if spatial:
        take(1)  # Global width
    for _ in range(nd):
        meta.extend([next(it), *take(2)])
    meta.extend(take(nd * nd))
    rooms = []
    for _ in range(nz):
        rooms.append((next(it), take(2 + 4*np_ + 32), *(() if chests else (take(8*8*6).reshape(8, 8, 6), take(64)))))
        if spatial:
            take(2 + 128 + 32)  # Zone width, layout, custom positions and rank offsets
    pipes, stops = [], []
    def sos():
        return take(int(next(it)) * 6).reshape(-1, 6)
    for st in range(ns):
        stops.append((next(it), *take(2)))
        for n in range(128):
            count = int(next(it))
            for _ in range(count):
                reed, factor, size, zone = map(int, [next(it) for _ in range(4)])
                pitch_gain = take(2)
                if spatial:
                    take(1)  # Rank index in the current section
                data = np.concatenate((pitch_gain, take((24 if reed else 17) + 6 + (0 if reed else 6 + 36))))
                dec, rad = sos(), sos()
                weights, voicing = take(len(rad)), sos()
                if character:
                    take(4)  # Wind wander depth and rate, wind sensitivity, wind pitch
                if jet_drive:
                    assert next(it) == '0', 'jet-drive voices are not supported by this comparison'
                pipes.append(((st, n, reed, factor, size, zone), data, dec, rad, weights, voicing))
    word = next(it)
    if version in ('ORGAN_NATIVE_6', 'ORGAN_NATIVE_7'):
        # Acoustic layout trailer: engine options, room, two microphones, zone positions.
        assert word == 'ACOUSTICS'
        take(4 + 7 + 3 + 12)  # engine, space, decay, predelay; options; box; microphones
        take(3 * int(next(it)))
        word = next(it)
    elif chests:
        # Late network and five options, box, microphones, images of both ends of each chest.
        assert word == 'ACOUSTICS'
        take(6 + 3 + 12)
        take(int(next(it)) * 4 * 2 * (np_ - 1))
        word = next(it)
    assert word == 'END'
    assert next(it, None) is None
    return meta, rooms, stops, pipes


def compare(a, b):
    assert a[0] == b[0] and a[2] == b[2]
    assert len(a[1]) == len(b[1]) and len(a[3]) == len(b[3])
    w = np.linspace(0, np.pi, 8193)
    errors = dict(room=0., room_filters=0., random=0., pipe=0., decimator=0.,
                  radiation=0., weights=0., voicing=0.)
    def update(key, x, y):
        assert x.shape == y.shape, (key, x.shape, y.shape)
        errors[key] = max(errors[key], float(np.max(np.abs(x-y), initial=0)))
    def response(key, x, y, freq):
        assert x.shape == y.shape
        if len(x):
            update(key, sosfreqz(x, worN=freq)[1], sosfreqz(y, worN=freq)[1])
    for x, y in zip(a[1], b[1]):
        assert x[0] == y[0]
        update('room', x[1], y[1])
        if len(x) > 2 and len(y) > 2:
            update('random', x[3], y[3])
            for i, j in zip(x[2], y[2]):
                response('room_filters', i, j, w)
    for x, y in zip(a[3], b[3]):
        # Delay capacity is not a coefficient: the native compiler reserves jet
        # headroom for a voice with wind pitch (docs/PIPE_CHARACTER.md).
        assert x[0][:4] + x[0][5:] == y[0][:4] + y[0][5:] and y[0][4] >= x[0][4], (x[0], y[0])
        for k, key in [(1, 'pipe'), (3, 'radiation'), (4, 'weights'), (5, 'voicing')]:
            update(key, x[k], y[k])
        response('decimator', x[2], y[2], w[::16])
    assert max(errors.values()) < 1e-8, errors
    print(f'{len(a[3])} pipes; max absolute differences: {errors}')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('compiler', type=Path)
    p.add_argument('organ', type=Path)
    p.add_argument('--rate', type=int, default=48000)
    a = p.parse_args()
    with tempfile.TemporaryDirectory() as t:
        ref, cpp = Path(t)/'reference.txt', Path(t)/'native.txt'
        export_bank(Organ.load(a.organ), ref, a.rate)
        with cpp.open('wb') as out:
            subprocess.run([str(a.compiler.resolve()), str(a.rate), str(a.organ.resolve())], stdout=out, check=True)
        compare(parse(ref), parse(cpp))
