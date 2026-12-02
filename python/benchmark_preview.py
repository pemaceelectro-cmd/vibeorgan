"""Offline callback budget benchmark (optional machine-specific gate).
No actual device deadlines are measured. Run without other CPU-heavy work.
"""
import argparse
import time
from pathlib import Path
import numpy as np
from organ_model import Organ
from stop_audio import StopAudio

ROOT = Path(__file__).parent
SR = 48000


def run(block, blocks=60):
    organ = Organ.load(ROOT.parent / 'examples/organs/07 French Eclectic - Sezanne - Saint Denis.organ.json')
    for entry in organ.registration:
        entry.enabled = True
    out = np.empty((block, 2), np.float32)
    results = []
    for rapid in (False, True):
        audio = StopAudio(layout=organ.layout)
        n = audio.publish_registration(organ, 60, seed=12, division='great')
        for _ in range(10):
            audio.callback(out, block)
        timings, preparation, releases, peaks = [], [], [], []
        # Same simulated 64 ms between notes for each block size (rounded).
        interval = max(1, round(.064*SR/block))
        for i in range(blocks):
            if rapid and i % interval == 0:
                start = time.perf_counter()
                audio.publish_registration(organ, 60+(i//interval)%12, seed=12+i, division='great')
                preparation.append((time.perf_counter()-start)*1000)
            start = time.perf_counter()
            audio.callback(out, block)
            timings.append((time.perf_counter()-start)*1000)
            assert not audio.last_error and np.isfinite(out).all() and not audio.clipping
            releases.append(len(audio.tail))
            peaks.append(audio.peak)
        budget = 1000*block/SR
        result = dict(case='rapid' if rapid else 'steady', pipes=n, block=block,
                    budget_ms=budget, median_ms=float(np.median(timings)),
                    p95_ms=float(np.percentile(timings, 95)), max_ms=max(timings),
                    over_budget=sum(v > budget for v in timings), blocks=blocks,
                    max_tails=max(releases), peak=max(peaks),
                    preparation_p95_ms=float(np.percentile(preparation, 95)) if preparation else None)
        print(result, flush=True)
        results.append(result)
    return results


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--blocksizes', nargs='+', type=int, default=[1024], choices=[256, 512, 1024, 2048, 4096])
    parser.add_argument('--blocks', type=int, default=60)
    parser.add_argument('--gate', action='store_true', help='Fail when any measured block exceeds its machine-specific budget')
    args = parser.parse_args()
    results = [r for b in args.blocksizes for r in run(b, args.blocks)]
    if args.gate and any(r['over_budget'] for r in results):
        raise SystemExit(1)
