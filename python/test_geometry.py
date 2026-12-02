"""Geometry-specific numerical regression and safety checks."""
import itertools
import math
import numpy as np
from scipy.signal import sosfilt
from pipe_geometry import bore_effects, radiation_sections, BoreRadiation
from bank_io import MODELS, load_factory_catalog, propagated_bank
from pitch import playable_notes, sounding_freq


def test_geometry():
    wide = bore_effects(440., 40., 1., False, .5)
    narrow = bore_effects(440., 10., 1., False, .5)
    assert wide[0] > narrow[0] and wide[1] > narrow[1]
    stopped = bore_effects(440., 40., 1., True, .5)
    assert math.isclose(stopped[0], wide[0]/2)
    tapered = bore_effects(440., 40., .5, False, .5)
    assert tapered[0] < wide[0] and tapered[1] < wide[1]
    checks = 0
    for sr, f, d, t, closed, length, reed in itertools.product((44100, 48000, 96000), (20., 440., 2093., 12000., 19000.), (.3, 10., 600.), (.2, 1., 8.), (False, True), (.1, 1., 3.), (False, True)):
        sos, w = radiation_sections(sr, f, d, t, closed, length, reed)
        assert np.isfinite(sos).all() and np.isfinite(w).all()
        for sec in sos:
            assert np.max(np.abs(np.roots(sec[3:]))) < 1., (sr, f, d, t, sec)
        checks += 1
    # Verify the compiled parallel filter against independent scipy reference.
    x = np.random.default_rng(42).standard_normal(4096)
    g = BoreRadiation()
    y = x.copy()
    g.process(y, 48000, 440, 20, 3, False, 1, True)
    sos, w = radiation_sections(48000., 440., 20., 3., False, 1., True)
    expected = (x+sum(a*sosfilt(s[None, :], x) for s, a in zip(sos, w)))/(1+sum(w))
    assert np.allclose(y, expected, rtol=1e-12, atol=1e-12)
    print(f'PASS: end correction, wall loss, taper, {checks} filter configurations; Numba vs SciPy', flush=True)


def test_engine():
    banks, ratios, _ = load_factory_catalog()
    checks = 0
    for key in (('flue', 'Principal'), ('flue', 'Bourdon'), ('reed', 'Bombarde'), ('reed', 'Vox humana')):
        model = MODELS[key[0]]
        cls = model.OrganJetDrive if key[0] == 'flue' else model.OrganReed
        notes = playable_notes(ratios[key])
        bank = banks[key]
        j = model.PARAM_INDEX['boreDiameter']
        propagated = propagated_bank(key[0], bank[69], 69)
        assert math.isclose(propagated[85, j], bank[69, j]/2)
        for m in (notes[0], 69, notes[-1]):
            f = sounding_freq(m, ratios[key])
            def engine():
                e = cls(seed=2026)
                for p, v in zip(model.PARAMS, bank[m]):
                    setattr(e, p[0], float(v))
                e.freq = f
                e.gate = True
                return e
            a, b = engine(), engine()
            x = a.process(4096)
            y = np.concatenate([b.process(256) for _ in range(16)])
            assert np.isfinite(x).all() and np.isfinite(y).all()
            assert np.allclose(x, y, rtol=1e-10, atol=1e-10), (key, m, np.max(abs(x-y)))
            b.note_off()
            assert np.isfinite(b.process(48000)).all()
            checks += 1
        # Geometry must influence the actual DSP output, not merely metadata.
        a, b = engine(), engine()
        a.freq = b.freq = 440.
        a.boreDiameter = 12.
        b.boreDiameter = 42.
        a.boreTaper = .6
        b.boreTaper = 3.
        x, y = a.process(24000), b.process(24000)
        assert np.isfinite(x).all() and np.isfinite(y).all() and np.max(np.abs(x-y)) > 1e-6
    print(f'PASS: {checks} low/mid/high block-invariance and release checks; geometry affects both engines; bore propagation', flush=True)

if __name__ == '__main__':
    test_geometry()
    test_engine()
