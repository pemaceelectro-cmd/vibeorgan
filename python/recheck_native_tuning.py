"""Independent, longer two-seed recheck of outliers from the full scan."""
import csv
from concurrent.futures import ProcessPoolExecutor
from audit_native_tuning import cases, measure, ROOT

def check(c):
    key,path,name,kind,note,f,row=c
    vals=[measure(kind,row,f,seed,True)[0] for seed in (42,7391)]
    return key,path,name,kind,note,f,*vals

def main():
    path=ROOT/'docs/upgrade/native-tuning.csv'
    with path.open() as file: bad={r['id'] for r in csv.DictReader(file) if not r['error_cents'] or abs(float(r['error_cents']))>1}
    jobs=[c for c in cases() if c[0] in bad]
    with (path.parent/'native-tuning-recheck.csv').open('w',newline='') as file, ProcessPoolExecutor(max_workers=3) as pool:
        w=csv.writer(file);w.writerow(['id','source','register','kind','midi','target_hz','seed42_cents','seed7391_cents'])
        for row in pool.map(check,jobs): w.writerow(row);file.flush()
if __name__=='__main__': main()
