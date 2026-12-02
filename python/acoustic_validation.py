"""Compare isolated pipe recordings and native synthetic tones, without redistribution.

Example: python acoustic_validation.py reference.wav --voice bank.voice.organ --midi 60
         --reference-onset 0.1 --reference-off 2.1 --output metrics.json
Use manually annotated note boundaries; room and microphone effects remain in the data.
"""
import argparse
import json
from pathlib import Path
import numpy as np
from scipy.io import wavfile
from scipy.signal import find_peaks
from pitch_estimator import estimate_pitch


def read_wave(path):
    rate, x = wavfile.read(path)
    if np.issubdtype(x.dtype, np.integer):
        info = np.iinfo(x.dtype)
        x = (x.astype(float) - (128 if x.dtype == np.uint8 else 0)) / (128 if x.dtype == np.uint8 else max(abs(info.min), info.max))
    else:
        x = x.astype(float)
    # Use one channel, not a stereo sum that can cancel harmonics.
    if x.ndim == 2:
        x = x[:, 0]
    if not np.isfinite(x).all():
        raise ValueError('Nonfinite recording')
    return rate, x


def analyze(rate, x, onset, off):
    x = np.asarray(x, dtype=float)
    if not 0 <= onset < off <= len(x) / rate or off - onset < .3:
        raise ValueError('Specify at least 0.3 seconds of sustained note inside the recording')
    start, end = round(onset * rate), round(off * rate)
    steady = x[start + (end-start)//2:end]
    steady = steady - np.mean(steady)
    f0 = estimate_pitch(steady, rate, high_resolution=True)
    if not f0 or not np.any(steady):
        raise ValueError('Unable to estimate a stable fundamental')
    n = len(steady); power = np.abs(np.fft.rfft(steady*np.hanning(n)))**2
    freq = np.fft.rfftfreq(n, 1/rate); power[0] = 0
    harmonic_power = []; mask = np.zeros(len(power), dtype=bool)
    for h in range(1, min(40, int((rate/2)/f0))+1):
        band = abs(freq-h*f0) <= max(3*rate/n, .003*h*f0)
        harmonic_power.append(float(power[band].sum())); mask |= band
    total = max(float(power.sum()), 1e-30)
    # Residual includes noise, window leakage, modulation and inharmonic energy.
    residual = float(power[~mask].sum()/total)
    hs = np.asarray(harmonic_power); relative = 10*np.log10(np.maximum(hs, 1e-30)/max(hs[0], 1e-30))
    peaks, _ = find_peaks(power)
    peaks = sorted(peaks, key=lambda k: power[k], reverse=True)[:12]
    frames = max(1, round(.01*rate))
    rms = np.array([np.sqrt(np.mean(x[i:i+frames]**2)) for i in range(start,len(x)-frames+1,frames)])
    sustain = np.sqrt(np.mean(steady**2)); times = np.arange(len(rms))*frames/rate
    def first_cross(threshold, after, descending=False):
        hits = np.where((times>=after) & ((rms<=threshold) if descending else (rms>=threshold)))[0]
        return float(times[hits[0]]-after) if len(hits) else None
    t10=first_cross(sustain*.1,0); t90=first_cross(sustain*.9,0)
    a = max(round(.12*rate), round(8*rate/f0)); pitches=[]; levels=[]
    for i in range(0,n-a+1,a):
        segment=steady[i:i+a]; value=estimate_pitch(segment,rate)
        if value and abs(value/f0-1)<.05: pitches.append(value)
        levels.append(float(np.sqrt(np.mean(segment**2))))
    return {'rate_hz':rate,'f0_hz':float(f0),'harmonic_db_relative_to_fundamental':relative.tolist(),
            'spectral_centroid_hz':float(np.sum(freq*power)/total), 'nonharmonic_residual_energy_fraction':residual,
            'strongest_spectral_peaks_hz':[float(freq[k]) for k in peaks],
            'sustained_rms':float(sustain),'attack_10_to_90_seconds':None if t10 is None or t90 is None else t90-t10,
            'release_to_minus_20db_seconds':first_cross(sustain*.1, off-onset, True),
            'pitch_std_cents':float(np.std(1200*np.log2(np.asarray(pitches)/f0))) if len(pitches)>1 else None,
            'amplitude_cv':float(np.std(levels)/max(np.mean(levels),1e-30)) if len(levels)>1 else None}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('reference'); source=p.add_mutually_exclusive_group(required=True)
    source.add_argument('--synthetic'); source.add_argument('--voice')
    p.add_argument('--midi',type=int,default=60)
    p.add_argument('--reference-onset',type=float,default=0.)
    p.add_argument('--reference-off',type=float,required=True)
    p.add_argument('--synthetic-onset',type=float,default=0.)
    p.add_argument('--synthetic-off',type=float)
    p.add_argument('--output',default='acoustic_metrics.json'); p.add_argument('--plot')
    args=p.parse_args(); rate,x=read_wave(args.reference)
    ref=analyze(rate,x,args.reference_onset,args.reference_off)
    if args.voice:
        from native_engine import NativePipe
        bank=json.loads(Path(args.voice).read_text(encoding='utf-8')); note=args.midi
        if not 0<=note<=127: raise ValueError('Invalid MIDI note')
        f=440*2**((note-69)/12)*bank['frequency_multiplier']
        pipe=NativePipe(bank['type'],bank['values'][note],f,12345); pipe.gate=True
        duration=args.reference_off-args.reference_onset; n=round(48000*duration)
        y=pipe.process(n); pipe.gate=False; y=np.r_[y,pipe.process(max(48000,pipe.release_samples))]
        synth=analyze(48000,y,0,n/48000)
    else:
        rate,y=read_wave(args.synthetic)
        synth=analyze(rate,y,args.synthetic_onset,args.synthetic_off if args.synthetic_off is not None else args.synthetic_onset+args.reference_off-args.reference_onset)
    result={'reference':ref,'synthetic':synth,'pitch_difference_cents':float(1200*np.log2(synth['f0_hz']/ref['f0_hz'])),
            'limitations':'First channel only; recording level and room response are not calibrated. Strong spectral peaks are not direct estimates of resonator formants. Noise residual includes leakage and modulation. A null release result means threshold not reached in the recording.'}
    Path(args.output).write_text(json.dumps(result,indent=2,allow_nan=False),encoding='utf-8')
    if args.plot:
        import matplotlib.pyplot as plt
        for label,metric in [('Reference',ref),('Synthetic',synth)]:
            v=metric['harmonic_db_relative_to_fundamental']; plt.plot(range(1,len(v)+1),v,marker='.',label=label)
        plt.xlabel('Harmonic number'); plt.ylabel('Relative level (dB)'); plt.legend(); plt.savefig(args.plot,dpi=160,bbox_inches='tight'); plt.close()


if __name__=='__main__':
    main()
