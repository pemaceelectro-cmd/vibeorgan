"""Update only room late_gain; preserve all stops, voices and source positions."""
import json
from pathlib import Path
from organ_layout import Layout
from shared_fdn_calibration import calibrate, late_impulse
from json_io import write_json_atomic
ROOT = Path(__file__).resolve().parent.parent

def run():
    for path in sorted((ROOT/'examples').rglob('*.organ.json')):
        doc = json.loads(path.read_text(encoding='utf-8'))
        layout = Layout.decode(doc['acoustics'])
        calibrated, result = calibrate(layout)
        doc['acoustics']['room']['late_gain'] = calibrated.room.late_gain
        Layout.decode(doc['acoustics'])
        write_json_atomic(path, doc)
        print(path.name, *(f'{v:.4f}' for v in result), flush=True)
    late_impulse.cache_clear()
if __name__ == '__main__':
    run()
