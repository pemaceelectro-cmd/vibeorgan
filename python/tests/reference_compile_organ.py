"""Development-only Python reference compiler for C++ coefficient parity tests.
Not called by the native plugin or standalone.
"""
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import argparse
import math
import tempfile
import os
import numpy as np
from scipy.signal import butter
from organ_model import Organ
from bank_io import MODELS, chiff_shape
from engine_utils import apply_parameters
from flue_dsp import OrganJetDrive, pipe_delays
from organ_reed_numba import OrganReed, MECHANICAL_PARAMS
from voice_pool import compact_delay
from pipe_geometry import bore_effects, radiation_sections
from harmonic_voicing import formant_of, sections, VOICING_NAMES
from fractional_delay import delay_coefficients
from vibeverb_dsp import Engine, N_PATHS

# Stable order used by C++ flue kernel. Delay coefficients and filter
# coefficients are compiled by the original Python implementations.
FLUE = ('pressure', 'driveAmt', 'loopBoost', 'outputLevel', 'noiseAttack', 'noiseSustain',
        'windAttack', 'windRelease', 'jetBias', 'windSustain', 'windDecay', 'chiffAttack',
        'chiffDecay', 'chiffRelease', 'feedbackScale', 'excitationScale', 'closed')

def export_bank(organ, path, sr=48000):
    if sr not in (44100, 48000, 88200, 96000, 176400, 192000):
        raise ValueError('Unsupported native sample rate')
    organ = Organ.decode(organ.encode())
    divs = sorted(organ.layout.divisions, key=lambda x: (x == 'pedal', x != 'great', x))
    zones = list(organ.layout.zones)
    path = Path(path)
    def line(*values):
        f.write(' '.join(str(v) for v in values)+'\n')
    def string(s):
        # Hex UTF-8 token avoids whitespace/escaping issues across platforms.
        line(s.encode('utf-8').hex())
    def array(a):
        line(*(format(float(x), '.17g') for x in np.asarray(a).ravel()))
    def sos(a):
        a = np.asarray(a).reshape(-1, 6)
        line(len(a))
        array(a)
    def delay(d, size):
        k, c = delay_coefficients(d, size)
        line(int(k))
        array(c)
    fd, tmp = tempfile.mkstemp(prefix='.native-', dir=path.parent, text=True)
    count = 0
    try:
        with os.fdopen(fd, 'w', encoding='ascii', newline='\n') as f:
            line('ORGAN_NATIVE_1', sr, len(divs), len(zones), len(organ.registration), N_PATHS)
            string(organ.name)
            array([organ.master])
            for d in divs:
                string(d)
                line(*organ.compass(d))
            for d in divs:
                line(*(int(d == s or (d, s) in organ.couplers) for s in divs))
            for z in zones:
                string(z.id)
                line(divs.index(z.id.rsplit('_', 1)[0]))
                array([10**(z.gain_db/20)])
                room = Engine(sr, z.params(organ.layout.room))
                array(room.paths)
                array(room.knobs)
                array(room.sos)
                array(room.random_values)
            for item in organ.registration:
                stop = item.stop
                d = stop.division_id
                string(stop.name)
                line(divs.index(d), int(item.enabled))
                for note in range(128):
                    resolved = ([r for r in stop.resolve(note, sr) if r.audible and stop.master > 0]
                              if organ.compass(d)[0] <= note <= organ.compass(d)[1] else [])
                    line(len(resolved))
                    for r in resolved:
                        kind = r.pipe.kind
                        reed = kind == 'reed'
                        count += 1
                        e = (OrganReed if reed else OrganJetDrive)(sr=sr, seed=1, compact=True)
                        apply_parameters(e, MODELS[kind].PARAMS, r.pipe.bank[r.midi])
                        e.freq = r.frequency
                        compact_delay(e, kind)
                        # Only prepare filter and mechanical coefficients; do not generate samples.
                        if reed:
                            from organ_reed_numba import oversampling_factor
                            factor = oversampling_factor(e.freq, sr)
                            size = len(e.buffer)
                        else:
                            e._update_filters()
                            factor = e.factor
                            size = e.buffers.shape[1]
                        fs = sr*factor
                        line(int(reed), factor, size, zones.index(organ.layout.zone_for(d, note)))
                        array([e.freq, r.gain*stop.master])
                        closed = bool(e.closed) if not reed else False
                        correction, attenuation, _ = bore_effects(e.freq, e.boreDiameter, e.boreTaper, closed, e.lengthRatio, reed)
                        if reed:
                            p = np.array([getattr(e, s[0]) for s in MECHANICAL_PARAMS])
                            p[10] += correction
                            p[11] *= attenuation
                            array(p)
                            delay(max(3., fs/e.freq*p[9]+p[10]*fs/1000), size)
                        else:
                            p = np.array([getattr(e, key) for key in FLUE])
                            p[2] *= attenuation
                            p[4], p[5], p[12] = chiff_shape(p[4], p[5], p[12], e.freq,
                                                            dict(r.pipe.definition.character),
                                                            r.pipe.definition.name, r.midi)
                            array(p)
                            bore, jet = pipe_delays(fs, e.freq, e.closed, e.lengthRatio, e.lengthOffset+correction, e.jetRatio, e.jetOffset, size)
                            delay(bore, size)
                            delay(jet, size)
                            array(np.c_[e.b, e.a])
                        sos(butter(8, .45*sr, fs=fs, output='sos') if factor > 1 else np.empty((0, 6)))
                        a, w = radiation_sections(float(sr), float(e.freq), e.boreDiameter, e.boreTaper, closed, e.lengthRatio, reed)
                        sos(a)
                        array(w)
                        sos(sections(float(sr), float(e.freq), tuple(float(getattr(e, k)) for k in VOICING_NAMES),
                                     formant_of(dict(r.pipe.definition.character))))
            line('END')
        os.replace(tmp, path)
    except BaseException:
        Path(tmp).unlink(missing_ok=True)
        raise
    return count

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('organ', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--rate', type=int, default=48000)
    a = parser.parse_args()
    print(f'{export_bank(Organ.load(a.organ),a.output,a.rate)} pipes exported')
