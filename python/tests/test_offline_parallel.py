"""Deterministic offline worker regression and optional benchmark."""
import pathlib, sys, time, statistics
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import numpy as np
from vibeorgan_midi_offline import OfflineEngine, Organ

def run(path, workers):
    org = Organ.load(path)
    for entry in org.registration:
        entry.enabled = True
    e = OfflineEngine(org, -6, workers)
    try:
        for d in org.layout.divisions:
            for n in (48, 49, 60, 61):
                e.on((d, n), d, n)
        e.change({'trem': {d: [5, .15] for d in org.layout.divisions}})
        e.render(1024) # compile and warm before measurement
        out = []
        elapsed = []
        for i in range(24):
            if i == 12:
                e.all_off()
            t = time.perf_counter()
            out.append(e.render(1024))
            elapsed.append(time.perf_counter()-t)
        return np.concatenate(out), sum(elapsed), e.max_pipes
    finally:
        e.close()

if __name__ == '__main__':
    path = pathlib.Path(__file__).resolve().parents[2]/'examples/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json'
    a, t1, n = run(path, 1)
    b, t2, _ = run(path, 4)
    np.testing.assert_array_equal(a, b)
    print(f'PASS: {n} pipes, bitwise equivalent, workers 1: {t1:.6f}s, workers 4: {t2:.6f}s')
