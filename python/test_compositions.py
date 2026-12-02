"""Regression tests for independent compositions without assuming a pedalboard."""
from pathlib import Path
import numpy as np
from organ_layout import Layout, STANDARD_COMPOSITIONS, composition_zones, default_layout
from organ_model import Organ
from stop_audio import StopAudio

ROOT = Path(__file__).resolve().parent.parent
EXAMPLES = ROOT / 'examples' / 'organs' / 'compositions'


def test():
    base = default_layout()
    for name, divisions in STANDARD_COMPOSITIONS.items():
        zones = composition_zones(base.room, divisions, base.zones)
        layout = Layout(base.room, zones).validate()
        assert layout.divisions == divisions
        assert len(zones) == 2 * len(divisions)
        for d in divisions:
            for note in (60, 61):
                zone = layout.zone_for(d, note)
                if d in base.divisions:
                    assert zone == base.zone_for(d, note)
        organ = Organ(layout=layout)
        assert set(organ.compasses) == set(divisions)
        for d in divisions:
            assert organ.compass(d) == (36, 67 if d == 'pedal' else 96)
        assert Organ.decode(organ.encode()).layout == layout
        for d in divisions[1:]:
            organ.set_couplers([(d, 'great')])
            assert set(organ.sounding_divisions(60, d)) == {d, 'great'}
        organ.set_layout(Layout(base.room, composition_zones(base.room, ('great',), zones)))
        assert not organ.couplers and tuple(organ.compasses) == ('great',)
    print('PASS: 8 compositions, zones, compass, couplers and persistence', flush=True)
    source = Organ.load(EXAMPLES.parent / '07 French Eclectic - Sezanne - Saint Denis.organ.json')
    count = 0
    for path in sorted(EXAMPLES.glob('*.organ.json')):
        organ = Organ.load(path)
        assert organ.layout.divisions in STANDARD_COMPOSITIONS.values()
        assert organ.layout.stereo_width == source.layout.stereo_width > 0
        assert all(z == source.layout.get(z.id) for z in organ.layout.zones)
        assert Organ.decode(organ.encode()).encode() == organ.encode()
        audio = StopAudio(48000, organ.layout)
        for d in organ.layout.divisions:
            assert {s.division_id for s in organ.stops_for_key(60, d)} == {d}
            assert audio.publish_registration(organ, 60, seed=13, division=d) > 0
            assert all(z == d + '_c' for _, _, z in audio.command.voices)
            out = np.empty((1024, 2), np.float32)
            peak = 0.
            for _ in range(12):
                audio.callback(out, len(out))
                assert np.isfinite(out).all() and not audio.last_error
                peak = max(peak, float(np.max(np.abs(out))))
            assert peak > 1e-8, (path, d)
            count += 1
    assert count == sum(map(len, STANDARD_COMPOSITIONS.values()))
    print(f'PASS: {count} independent division previews in eight playable examples', flush=True)


if __name__ == '__main__':
    test()
