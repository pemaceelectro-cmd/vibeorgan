"""Independent sustained two-window check on all reachable organ pipes."""
import csv
from concurrent.futures import ProcessPoolExecutor
from audit_organ_tuning import cases
from audit_native_tuning import ROOT, measure


def verify(c):
    key,path,name,kind,note,f,cents,row,uses=c
    e,rms=measure(kind,row,f,42,True)
    return key,path,name,kind,note,f,cents,uses,e,rms


def main():
    jobs=cases(); path=ROOT/'docs/upgrade/organ-tuning-independent.csv'
    with path.open('w',newline='',encoding='utf-8') as file, ProcessPoolExecutor(max_workers=3) as pool:
        w=csv.writer(file);w.writerow(['id','organ','register','kind','midi','target_hz','detune_cents','occurrences','error_cents','rms'])
        for i,r in enumerate(pool.map(verify,jobs,chunksize=8),1):
            w.writerow(r)
            if i%50==0:file.flush()
            if i%250==0:print(i,flush=True)
if __name__=='__main__':main()
