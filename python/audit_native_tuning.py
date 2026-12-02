"""Measure native pipe pitch across deduplicated embedded and factory banks."""
import argparse
import csv
import hashlib
import json
import math
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import numpy as np
from native_engine import NativePipe
from pitch import playable_notes, sounding_freq
from pitch_estimator import estimate_pitch

ROOT = Path(__file__).resolve().parent.parent

def banks():
    paths = [ROOT/'python/factory_presets.json'] + sorted((ROOT/'examples').rglob('*.voice.organ')) + sorted((ROOT/'examples').rglob('*.json'))
    def walk(x):
        if isinstance(x, dict):
            if {'type','values','frequency_multiplier','parameters'} <= x.keys() and x['type'] in ('flue','reed'):
                yield x
            else:
                for v in x.values(): yield from walk(v)
        elif isinstance(x, list):
            for v in x:
                if isinstance(v,(dict,list)): yield from walk(v)
    for path in paths:
        for b in walk(json.loads(path.read_text(encoding='utf-8-sig'))):
            yield path, b

def cases():
    seen = set()
    for path,b in banks():
        for note in playable_notes(b['frequency_multiplier']):
            f = sounding_freq(note,b['frequency_multiplier']); row = tuple(b['values'][note]); kind=b['type']
            key=hashlib.sha256(repr((kind,f,row)).encode()).hexdigest()
            if key not in seen:
                seen.add(key)
                yield key,str(path.relative_to(ROOT)),b['register'],kind,note,f,row

def measure(kind,row,f,seed=1729,robust=False):
    with NativePipe(kind,row,f,seed) as p:
        p.gate=True
        p.process(round(48000*max(1.0 if robust else .55,(64 if robust else 30)/f)))
        x=p.process(round(48000*max(.40 if robust else .25,(20 if robust else 12)/f))*(2 if robust else 1))
    if not np.isfinite(x).all(): return None,None
    rms=float(np.sqrt(np.mean(x*x)))
    es=[estimate_pitch(v,48000, f>2000) for v in np.array_split(x,2 if robust else 1)]
    if any(v is None for v in es): return None,rms
    return max((1200*math.log2(v/f) for v in es),key=abs),rms

def test(c):
    key,path,name,kind,note,f,row=c
    try:
        e,rms=measure(kind,row,f)
        return key,path,name,kind,note,f,e,rms,'ok' if e is not None else 'unresolved'
    except Exception as e:
        return key,path,name,kind,note,f,None,None,str(e)

def main():
    ap=argparse.ArgumentParser(description=__doc__); ap.add_argument('--workers',type=int,default=4); ap.add_argument('--output',type=Path,default=ROOT/'docs/upgrade/native-tuning.csv'); args=ap.parse_args()
    jobs=list(cases()); print(f'{len(jobs)} unique rows',flush=True)
    with args.output.open('w',newline='',encoding='utf-8') as file, ProcessPoolExecutor(max_workers=args.workers) as pool:
        w=csv.writer(file); w.writerow(['id','source','register','kind','midi','target_hz','error_cents','rms','status'])
        for i,r in enumerate(pool.map(test,jobs,chunksize=8),1):
            w.writerow(r)
            if i%50==0: file.flush()
            if i%250==0: print(i,flush=True)
if __name__=='__main__': main()
