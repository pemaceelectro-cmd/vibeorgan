"""Full-range validation of changed tonal ranks and embedded examples."""
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from bank_io import MODELS, load_factory_catalog
from continuity import validate_audio_bank
from stop_io import load_voice
from organ_model import Organ
from json_io import read_json, write_json_atomic
from pitch import sounding_freq
from vox_humana_profile import formant_frequency
from pipe_geometry import C, bore_effects
import argparse
ROOT = Path(__file__).resolve().parent

def main(save_report=False):
    paths = [next((ROOT.parent / 'examples'/'voices').glob('*Vox humana.voice.organ'))]+[ROOT.parent / 'examples'/'tonal'/s/'voice_banks'/f'Vox humana [{s.title()}].voice.organ' for s in ('classical', 'romantic')]
    voices = list(map(load_voice, paths))
    by_name = {v.name: v for v in voices}
    banks, _, _ = load_factory_catalog()
    np.testing.assert_array_equal(voices[0].bank, banks['reed', 'Vox humana'])
    for v in voices:
        assert v.kind == 'reed' and v.voice_ratio == 1.
    ix = MODELS['reed'].PARAM_INDEX
    for m in range(36, 89):
        f = sounding_freq(m, 1.)
        row = voices[0].bank[m]
        _, _, length = bore_effects(f, row[ix['boreDiameter']], row[ix['boreTaper']], False, row[ix['lengthRatio']], True)
        assert abs(C/(4*length)/formant_frequency(f)-1) < 1e-10
        assert row[ix['lengthRatio']] < .36
    MODELS['reed'].OrganReed().warmup()
    with ProcessPoolExecutor(max_workers=3) as pool:
        result = list(pool.map(validate_audio_bank, [(('reed', v.name), v.bank, 1., 20261213, dict(v.character)) for v in voices]))
    report = {name: {**stats, 'rows': rows, 'seed': 20261213} for name, stats, rows in result}
    for name, stats, rows in result:
        assert not stats['pitch_failures'] and stats['level_max_db'] < .5 and stats['harmonic_max_db'] < 8 and stats['min_level_dbfs'] > -90, (name, stats)
        hs = {r['midi']: r['harmonics'] for r in rows}
        assert hs[57][7] > hs[57][3]+8 and hs[69][7] > hs[69][2]+8 and hs[81][5] > hs[81][1]+4
    count = 0
    for path in sorted((ROOT.parent / 'examples'/'organs').glob('*.organ.json')):
        for entry in Organ.load(path).registration:
            for v in entry.stop.library.values():
                if v.name in by_name:
                    # As in test_zones: platform math may round the last bit of a generated value.
                    np.testing.assert_allclose(v.bank, by_name[v.name].bank, rtol=0., atol=1e-14)
                    count += 1
    assert count == 18  # The 50-instrument catalogue embeds 18 copies of these banks.
    if save_report:
        write_json_atomic(ROOT/'vox_humana_validation.json', {'seed': 20261213, 'presets': report, 'embedded_rank_count': count})
        tonal = read_json(ROOT/'tonal_validation.json')
        for name, stats in report.items():
            if '[' in name:
                tonal['presets'][name] = stats
        write_json_atomic(ROOT/'tonal_validation.json', tonal)
    print(f'PASS: {sum(s["tested"] for _,s,_ in result)} independently measured notes, {count} embedded ranks, formant contrast')
if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--report', action='store_true')
    main(parser.parse_args().report)
