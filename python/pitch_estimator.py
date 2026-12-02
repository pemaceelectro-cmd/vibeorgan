"""Shared, target-independent pitch estimation for both physical models."""
import math
import numpy as np
from scipy.signal import correlate, find_peaks, resample_poly
from scipy.fft import rfft, next_fast_len

# Pitch estimator for calibration tools;
# distinguish nominal pitch from measured pitch.
def estimate_pitch(samples, sr, high_resolution=False):
    samples = np.asarray(samples, dtype=float)
    if samples.ndim != 1 or len(samples) < 12 or not np.isfinite(samples).all():
        return None
    x = samples - np.mean(samples)
    peak = float(np.max(np.abs(x)))
    if peak < 1e-12:
        return None
    x = x / peak
    original, original_sr = x, sr
    if high_resolution:
        x = resample_poly(x, 4, 1)
        sr *= 4
    lo, hi = max(2, int(sr/(.45*original_sr))), min(len(x)//3-1, int(sr/1.8))
    if hi <= lo:
        return None
    ac = correlate(x, x, mode='full', method='fft')[len(x)-1:]
    energy = np.r_[0., np.cumsum(x*x)]
    lags = np.arange(hi+2)
    norm = np.sqrt(np.maximum((energy[len(x)-lags])*(energy[-1]-energy[lags]), 1e-30))
    ac = ac[:hi+2]/norm
    peaks, _ = find_peaks(ac)
    peaks = peaks[(peaks >= lo)&(peaks <= hi)]
    if not len(peaks):
        return None
    best = np.max(ac[peaks])
    if best < .65:
        return None
    k = int(peaks[ac[peaks] >= max(.65, .92*best)][0])
    def refine(index):
        a, b, c = ac[index-1:index+2]
        den = a-2*b+c
        delta = .5*(a-c)/den if abs(den) > 1e-12 else 0.
        return index + float(np.clip(delta, -.5, .5))
    period = refine(k)
    # Average timing over several cycles: the parabolic error of a single
    # short lag becomes significant in the highest notes.
    estimates = [period]
    for harmonic in range(2, 9):
        center = harmonic*period
        if center + 2 > hi:
            break
        candidates = peaks[(np.abs(peaks-center) <= max(2., .025*center)) & (ac[peaks] >= .65)]
        if len(candidates):
            index = int(candidates[np.argmax(ac[candidates])])
            estimates.append(refine(index)/harmonic)
    coarse = sr/float(np.median(estimates))
    # Refine the independent autocorrelation candidate by spectral analysis.
    # No target MIDI frequency is used, so wrong modes remain detectable.
    if high_resolution or coarse < 40.:
        n = len(original)
        nfft = next_fast_len(4*n)
        spec = np.abs(rfft(original*np.hanning(n), nfft))
        bins = original_sr/nfft
        lo = max(1, int(.96*coarse/bins))
        hi = min(len(spec)-2, int(math.ceil(1.04*coarse/bins)))
        if hi >= lo:
            j = lo+int(np.argmax(spec[lo:hi+1]))
            if spec[j] > 1e-12 and spec[j] >= .025*np.max(spec):
                a, b, c = np.log(np.maximum(spec[j-1:j+2], 1e-30))
                den = a-2*b+c
                if den < 0 and spec[j] >= max(spec[j-1], spec[j+1]):
                    refined = (j+np.clip(.5*(a-c)/den, -.5, .5))*bins
                    if abs(refined/coarse-1) < .02:
                        return float(refined)
        if high_resolution:
            # A very short period can be missed by discrete autocorrelation:
            # reject unsupported subharmonics using actual spectral energy.
            # Only a strong narrow spectral line may override the AC candidate.
            j = int(np.argmax(spec[1:-1]))+1
            width = max(4, int(math.ceil(3*nfft/n)))
            concentrated = np.sum(spec[max(0, j-width):j+width+1]**2) / max(np.sum(spec**2), 1e-30)
            if concentrated >= .45 and j*bins > coarse*1.25:
                # Look for a real lower fundamental with a strong line at an
                # integer divisor; do not infer a subharmonic from lags alone.
                fundamental = j
                for h in range(2, 9):
                    center = j/h
                    r = max(2, int(math.ceil(center*.001)))
                    a0 = max(1, int(center)-r)
                    a1 = min(len(spec)-2, int(center)+r)
                    if a1 < a0:
                        continue
                    k0 = a0+int(np.argmax(spec[a0:a1+1]))
                    if spec[k0] >= .06*spec[j]:
                        fundamental = k0
                j = fundamental
                a, b, c = np.log(np.maximum(spec[j-1:j+2], 1e-30))
                den = a-2*b+c
                if den < 0 and spec[j] >= max(spec[j-1], spec[j+1]):
                    return float((j+np.clip(.5*(a-c)/den, -.5, .5))*bins)
    return coarse

