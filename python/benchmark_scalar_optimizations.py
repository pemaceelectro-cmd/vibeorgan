import sys, time, statistics, numpy as np
from organ_layout import default_layout
from zone_audio import ZoneBus
layout = default_layout()
keys = [z.id for z in layout.zones]
rng = np.random.default_rng(42)
signals = {k: rng.normal(0, .01, 256) for k in keys}
out = np.empty((256, 2))
for count in (1, 2, 6):
    ks = keys[:count]
    x = {k: signals[k] for k in ks}
    b = ZoneBus(48000, layout, ks)
    b.render(x, out)
    times = []
    for r in range(5):
        t = time.perf_counter()
        for i in range(188):
            b.render(x, out)
        times.append(time.perf_counter()-t)
    print(count, statistics.median(times), flush=True)
