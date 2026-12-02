import sys, time, numpy as np
from organ_layout import default_layout
from zone_audio import ZoneBus
from vibeverb_dsp import Engine, make_targets
from statistics import median
layout = default_layout()
keys = [z.id for z in layout.zones]
sr = 48000
rng = np.random.default_rng(42)
x = {k: rng.normal(0, .01, 256) for k in keys}
out = np.empty((256, 2))
temp = np.empty_like(out)
for n in (1, 2, 6):
    ks = keys[:n]
    bus = ZoneBus(sr, layout, ks)
    old = []
    for k in ks:
        z = layout.get(k)
        p = z.params(layout.room)
        e = Engine(sr, p)
        e.warmup()
        old.append((k, e, make_targets(p, sr), 10**(z.gain_db/20)))
    def before():
        out.fill(0)
        for k, e, t, g in old:
            e._process_prevalidated(x[k], t, 0, temp)
            out[:] += g*temp
    def after():
        bus.render({k: x[k] for k in ks}, out)
    times = []
    for f in (before, after):
        f()
        a = []
        for j in range(3):
            t = time.perf_counter()
            for i in range(188):
                f()
            a.append(time.perf_counter()-t)
        times.append(median(a))
    print(n, times, flush=True)
