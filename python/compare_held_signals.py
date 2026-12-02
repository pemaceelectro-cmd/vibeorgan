"""Usage: python compare_held_signals.py /path/to/vibeorgan_studio_release"""
import sys, hashlib
from pathlib import Path
import numpy as np
sys.path.insert(0, sys.argv[1])
from bank_io import load_factory_catalog, MODELS
from engine_utils import apply_parameters
from pitch import sounding_freq
banks, ratios, _ = load_factory_catalog()
h = hashlib.sha256()
count = 0
for key, bank in banks.items():
    for m in (36, 69, 96):
        f = sounding_freq(m, ratios[key])
        if not 20 <= f < 21600:
            continue
        model = MODELS[key[0]]
        e = (model.OrganJetDrive if key[0] == 'flue' else model.OrganReed)(seed=123)
        apply_parameters(e, model.PARAMS, bank[m])
        e.freq = f
        e.gate = True
        e.warmup()
        for _ in range(4):
            h.update(e.process(1024).tobytes())
            count += 1024
print(count, h.hexdigest())
