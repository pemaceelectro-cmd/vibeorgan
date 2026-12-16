"""Check organ-only acoustic ownership, atomic import and example playback."""
from dataclasses import replace
from pathlib import Path
import tempfile
import numpy as np

from bank_io import decode_bank
from organ_model import Organ
from organ_layout import Layout, PRESET_DIR, default_layout, preset_names
from section_stop import Stop
from stop_audio import StopAudio
from json_io import read_json

ROOT = Path(__file__).resolve().parent


def rejected(fn):
    try:
        fn()
    except (ValueError, KeyError, TypeError):
        return
    raise AssertionError('Invalid data accepted')


def test_ownership():
    organ = Organ.load(ROOT.parent / 'examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json')
    data = organ.encode()
    room = data['acoustics']['room']
    assert not {'sx', 'sy', 'sz'} & room.keys()
    rejected(lambda: Organ.decode(dict(data, version=2)))
    rejected(lambda: Organ.decode(dict(data, reverb={})))
    rejected(lambda: Layout.decode(dict(data['acoustics'], room={**room, 'sx': .5})))
    stop = organ.registration[0].stop
    original = stop.encode()
    voice = next(iter(stop.library.values())).encode()
    rejected(lambda: Stop.decode(dict(original, reverb={})))
    rejected(lambda: decode_bank(dict(voice, acoustics={})))
    bad = stop.encode()
    bad['sections'][0]['pipes'][0]['reverb'] = {}
    rejected(lambda: Stop.decode(bad))
    bad_stop = Stop.decode(original)
    bad_stop.division_id = 'missing'
    count = len(organ.registration)
    rejected(lambda: organ.add_stops([stop, bad_stop]))
    assert len(organ.registration) == count
    organ.add_stop(stop, False)
    copied = organ.registration[-1].stop
    copied.sections[0].pipes[0].curve[69] = .25
    assert stop.encode() == original
    assert not organ.remove_stop(-1).enabled
    # Persist custom acoustics without relying on a preset file on reload.
    organ.layout = replace(organ.layout, room=replace(organ.layout.room, wet=.23), preset='Custom')
    with tempfile.TemporaryDirectory() as d:
        path = organ.save(Path(d)/'Custom')
        restored = Organ.load(path)
        assert restored.layout == organ.layout and restored.layout.room.wet == .23
        assert restored.registration[0].stop.encode() == original
    for name in preset_names():
        template = Organ.load(PRESET_DIR/(name+'.organ.json'))
        assert not template.registration
        assert len(template.layout.zones) == 6
    print(f'PASS: organ-only acoustic schema, strict nested stop/voice checks, transactional imports, independent copies, custom room round trip, {len(preset_names())} organ templates')


def test_examples():
    for path in sorted((ROOT.parent / 'examples' / 'organs').glob('*.organ.json')):
        organ = Organ.load(path)
        audio = StopAudio(48000, organ.layout)
        peak = 0.
        # The Italian manual ends at a2 (MIDI 81): play the top note within the compass.
        top = max(high for _, high in organ.compasses.values())
        for midi in (60, 61, 69, min(84, top)):
            count = audio.publish_registration(organ, midi, seed=22)
            assert count > 0
            assert all(zone.endswith('_cs' if midi%2 else '_c') for _, _, zone in audio.command[1])
            out = np.empty((256, 2), dtype=np.float64)
            for _ in range(40):
                audio.callback(out, 256)
                assert np.isfinite(out).all()
                peak = max(peak, audio.peak)
        assert 0 < peak < 1., (path.name, peak)
        print(f'{path.stem}: {len(organ.registration)} stops, {len(organ.layout.zones)} zones, peak {peak:.6f}')
    print('PASS: example-registration previews, finite audio, no clipping')


if __name__ == '__main__':
    test_ownership()
    test_examples()
