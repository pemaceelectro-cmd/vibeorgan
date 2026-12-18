"""Radiation voicing stability and family signatures."""
import itertools
from pathlib import Path
import numpy as np
from scipy.signal import sosfilt
from bank_io import MODELS, load_factory_catalog
from continuity import measure
from harmonic_voicing import HARMONICS, VOICING_NAMES, HarmonicVoicing, sections, response_db
from pitch import frequency_status

ROOT = Path(__file__).resolve().parent


def test_filters():
    checks = 0
    for sr, f, db in itertools.product((44100., 48000., 96000.), (20., 32.7, 440., 2000., 5000., 10000., 19000., 21000.), (-36., -12., 0., 12., 36.)):
        if frequency_status(f, sr):
            continue
        for gains in ((db,)*7, tuple(db*(-1)**h for h in HARMONICS)):
            sos = sections(sr, f, gains)
            assert np.isfinite(sos).all()
            for sec in sos:
                assert np.max(np.abs(np.roots(sec[3:]))) < 1.
            if len(sos):
                x = np.random.default_rng(42).standard_normal(4096)
                y = sosfilt(sos, x)
                assert np.isfinite(y).all()
            checks += 1
    class Engine:
        sr = 48000.
        freq = 440.
    e = Engine()
    for key in VOICING_NAMES:
        setattr(e, key, 0.)
    original = np.random.default_rng(3).standard_normal(4800)
    v = HarmonicVoicing()
    x = original.copy()
    v.process(x, e)
    assert np.array_equal(x, original)  # zero trims are an exact bypass
    e.harmonic2Gain = 12.
    e.harmonic3Gain = -6.
    a = HarmonicVoicing()
    b = HarmonicVoicing()
    y = original.copy()
    z = original.copy()
    a.process(y, e)
    for i in range(0, len(z), 127):
        b.process(z[i:i+127], e)
    assert np.array_equal(y, z)
    assert not np.array_equal(y, original)
    assert response_db(48000., 440., (12., 0., 0., 0., 0., 0., 0.), [2])[0] > 11.99
    print(f'PASS: {checks} voicing filter configurations, stable poles, finite audio, exact bypass and block invariance')


def test_signatures():
    banks, ratios, _ = load_factory_catalog()
    reports = {}
    names = ('Principal', 'Bourdon', 'Open Flute', 'Gedackt', 'Salicional', 'Gambe', 'Trompette', 'Hautbois', 'Cromorne', 'Vox humana', 'Clarinette')
    for name in names:
        key = next(k for k in banks if k[1] == name)
        model = MODELS[key[0]]
        engine = (model.OrganJetDrive if key[0] == 'flue' else model.OrganReed)(seed=91)
        assert ratios[key] == 1.
        for m, f in ((57, 220.), (69, 440.), (81, 880.)):
            err, db, h = measure(engine, model, banks[key][m], f, 91, True)
            assert err is not None and abs(err) < 2. and np.isfinite(db)
            reports[name, m] = h
    h = lambda name, m: reports[name, m]
    for m in (57, 69, 81):
        assert h('Principal', m)[1] > h('Open Flute', m)[1]+7.
        assert h('Bourdon', m)[1] < h('Bourdon', m)[2]-25.
        assert h('Gedackt', m)[2] > h('Bourdon', m)[2]+2.
        assert h('Trompette', m)[3] > h('Principal', m)[3]+7.
        assert h('Clarinette', m)[1] < h('Clarinette', m)[2]-13.
    # Vocal formant moves more slowly than pitch, rather than following H5.
    assert h('Vox humana', 57)[7] > h('Vox humana', 57)[3]+8.
    assert h('Vox humana', 69)[7] > h('Vox humana', 69)[2]+8.
    assert h('Vox humana', 81)[5] > h('Vox humana', 81)[1]+4.
    # The strings get most of their partials from the jet drive (string_voicing.py): their
    # residual trims are fitted to it, so their signature is checked on the native jet pipe,
    # with the factory character, instead of the Python reference loop above.
    strings = native_signatures(('Gambe', 'Principal'), banks)
    for m in (57, 69, 81):
        assert strings['Gambe', m][3] > strings['Principal', m][3]+6.
        assert strings['Gambe', m][6] > -45.
    print(f'PASS: {len(reports)} independently rendered equal-pitch family signatures (220, 440, 880 Hz), '
          f'{len(strings)} native string signatures')


def native_signatures(names, banks):
    from bank_io import factory_characters
    from native_pipe import NativePipe
    characters = factory_characters()
    out = {}
    for name in names:
        key = next(k for k in banks if k[1] == name)
        for m, f in ((57, 220.), (69, 440.), (81, 880.)):
            with NativePipe(key[0], banks[key][m], f, seed=91, character=characters.get(key)) as pipe:
                pipe.gate = True
                x = pipe.process(96000)[-48000:]
            spectrum = np.abs(np.fft.rfft(x * np.hanning(len(x))))
            peak = lambda k: spectrum[k*int(f)-3:k*int(f)+4].max()
            out[name, m] = [20*np.log10(peak(k)/peak(1)) for k in range(1, 9)]
    return out


if __name__ == '__main__':
    test_filters()
    test_signatures()
