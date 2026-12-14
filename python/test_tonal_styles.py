"""Regression: tonal changes are real, portable and do not alter pitch controls."""
from dataclasses import replace
from pathlib import Path
from tempfile import TemporaryDirectory
import numpy as np
from bank_io import MODELS
from harmonic_voicing import VOICING_NAMES
from json_io import read_json
from stop_io import load_voice
from section_stop import Stop
from tonal_styles import PROFILES, style_library, export_styles, styled_voice, uses_jet
from style_levels import LIMIT_DB, correction_db
from catalogue_30 import RECIPES
from organ_model import Organ
from continuity import measure
from pitch import sounding_freq
from retune_factory import tune_row
from native_pipe import NativePipe
from pitch_estimator import estimate_pitch

ROOT = Path(__file__).resolve().parent
EXAMPLES = ROOT.parent / 'examples'
SR = 48000


def jet_measure(voice, note, seed):
    """Held pitch error (cents), level (dB) and H1..H8 relative to H1 (dB) of a
    jet-drive voice, rendered natively with its character as the products do. The
    Python reference engine has only the original loop, which reads the held
    pressure of these voices differently (pressure x windSustain)."""
    f = sounding_freq(note, voice.voice_ratio)
    pipe = NativePipe('flue', voice.bank[note], f, seed=seed, character=dict(voice.character))
    pipe.gate = True
    x = pipe.process(int(1.6 * SR))[-int(.5 * SR):]
    pipe.close()
    ys = [estimate_pitch(v, SR, f > 2000) for v in np.array_split(x, 2)]
    err = None if any(v is None for v in ys) else max((1200 * np.log2(v / f) for v in ys), key=abs)
    level = float(20 * np.log10(max(np.sqrt(np.mean(x * x)), 1e-15)))
    spectrum = np.abs(np.fft.rfft((x - x.mean()) * np.hanning(len(x))))
    bins = np.fft.rfftfreq(len(x), 1 / SR)
    amps = [spectrum[np.abs(bins - h * f) < .1 * f].max() for h in range(1, 9)]
    return err, level, [float(20 * np.log10(max(a / amps[0], 1e-5))) for a in amps]


def test():
    base = {v.name: v for v in map(load_voice, (EXAMPLES/'voices').glob('*.voice.organ'))}
    libraries = {style: style_library(base, style) for style in PROFILES}
    cases = 0
    for style, lib in libraries.items():
        for name, voice in lib.items():
            original = base[name]
            model = MODELS[voice.kind]
            speech = ('windSustain', 'pressure', 'windDecay', 'windAttack') if voice.kind == 'flue' else ()
            changed_columns = {model.PARAM_INDEX[k] for k in (*VOICING_NAMES, 'outputLevel', *speech)}
            fixed = sorted(set(range(voice.bank.shape[1])) - changed_columns)
            np.testing.assert_array_equal(voice.bank[:, fixed], original.bank[:, fixed])
            if speech:
                # The held pressure is kept: same steady tone. The jet drive holds
                # `pressure` itself; the original loop holds pressure x windSustain.
                ix = model.PARAM_INDEX
                if uses_jet(original):
                    np.testing.assert_array_equal(voice.bank[:, ix['pressure']],
                                                  original.bank[:, ix['pressure']])
                else:
                    np.testing.assert_allclose(voice.bank[:, ix['pressure']] * voice.bank[:, ix['windSustain']],
                                               original.bank[:, ix['pressure']] * original.bank[:, ix['windSustain']],
                                               rtol=1e-12)
            assert not np.array_equal(voice.bank, original.bank)
            if voice.kind == 'flue' and uses_jet(original):
                # The style keeps the level change it had on the original loop (style_levels.py).
                correction = correction_db(name, style)
                assert correction is not None and np.abs(correction).max() <= LIMIT_DB, (name, style)
                level = model.PARAM_INDEX['outputLevel']
                plain = styled_voice(original, style, level_fit=False).bank[:, level]
                np.testing.assert_allclose(voice.bank[:, level],
                                           np.clip(plain * 10 ** (correction / 20), 0, 4), rtol=1e-12)
            assert voice.voice_ratio == original.voice_ratio
            delivered_voice = load_voice(EXAMPLES/'tonal'/style/'voice_banks'/voice.source)
            assert replace(delivered_voice, bank=voice.bank).same_as(voice)
            np.testing.assert_allclose(delivered_voice.bank, voice.bank, rtol=0., atol=1e-14)
        for path in (EXAMPLES/'tonal'/style/'stop_library').glob('*.stop.json'):
            stop = Stop.decode(read_json(path))
            assert all(v.name.endswith(f'[{style.title()}]') for v in stop.library.values())
            cases += 1
    assert cases == 88
    with TemporaryDirectory() as tmp:
        folder = Path(tmp)
        export_styles(folder, base, sorted((EXAMPLES/'stops').glob('*.stop.json')))
        delivered = sorted(p.relative_to(EXAMPLES/'tonal') for p in (EXAMPLES/'tonal').rglob('*') if p.is_file())
        actual = sorted(p.relative_to(folder) for p in folder.rglob('*') if p.is_file())
        assert len(actual) == 150 and actual == delivered
        for path in actual:
            generated = read_json(folder/path)
            delivered_doc = read_json(EXAMPLES/'tonal'/path)
            if path.name.endswith('.stop.json'):
                pairs = [(a['voice'], b['voice']) for a, b in
                         zip(generated['voices'], delivered_doc['voices'], strict=True)]
            else:
                pairs = [(generated, delivered_doc)]
            for a, b in pairs:
                np.testing.assert_allclose(a.pop('values'), b.pop('values'), rtol=0., atol=1e-14)
            assert generated == delivered_doc
    for recipe in RECIPES[:10]:
        organ = Organ.load(EXAMPLES/'organs'/(recipe.name+'.organ.json'))
        names = [voice.name for entry in organ.registration for voice in entry.stop.library.values()]
        if recipe.style == 'neutral':
            assert all('[' not in name for name in names)
        else:
            assert all(name.endswith(f'[{recipe.style.title()}]') for name in names)
    # Measured spectral contrast at matched native pitch. No FFT target substitution.
    for name, harmonic, direction, threshold in [('Principal', 5, 1, 8), ('Bourdon', 3, 1, 3), ('Open Flute', 3, 1, 4), ('Gambe', 4, -1, 3), ('Trompette', 2, -1, 1)]:
        model = MODELS[base[name].kind]
        engine = (model.OrganJetDrive if base[name].kind == 'flue' else model.OrganReed)()
        engine.warmup()
        spectra = []
        for style in PROFILES:
            voice = libraries[style][name]
            if voice.kind == 'flue' and uses_jet(voice):
                err, level, h = jet_measure(voice, 69, 20261201)
            else:
                err, level, h = measure(engine, model, voice.bank[69], sounding_freq(69, voice.voice_ratio), 20261201, True)
            assert err is not None and abs(err) <= 2 and level > -90
            spectra.append(h[harmonic-1])
        difference = direction * (spectra[0] - spectra[1])
        assert difference >= threshold, (name, harmonic, difference)
        print(f'{name} H{harmonic}: Classical {spectra[0]:.2f} dB, Romantic {spectra[1]:.2f} dB')
    # Regression of the extracted single-row tuner, one flue and one reed.
    for name in ('Principal', 'Trompette'):
        v = base[name]
        model = MODELS[v.kind]
        engine = (model.OrganJetDrive if v.kind == 'flue' else model.OrganReed)()
        engine.warmup()
        row, report, _, _ = tune_row(engine, model, v.bank[69], sounding_freq(69, v.voice_ratio), 20261129)
        assert report['error_cents'] is not None and abs(report['error_cents']) <= 2
        idx = model.PARAM_INDEX['lengthOffset' if v.kind == 'flue' else 'reedOffset']
        np.testing.assert_array_equal(np.delete(row, idx), np.delete(v.bank[69], idx))
    print('PASS: 62 tonal voices, 88 tonal stops, reproducible styles, five measured spectral differences, unchanged oscillator parameters and extracted tuning routine')


if __name__ == '__main__':
    test()
