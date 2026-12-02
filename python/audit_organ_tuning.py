"""Check every reachable example-organ rank/note including intentional detune."""
import csv
import json
import hashlib
from concurrent.futures import ProcessPoolExecutor
from audit_native_tuning import ROOT, measure
from pitch import sounding_freq, frequency_status


def cases():
    seen={}
    for path in sorted((ROOT/'examples/organs').rglob('*.organ.json')):
        d=json.loads(path.read_text(encoding='utf-8-sig'))
        for entry in d['stops']:
            stop=entry['stop']; voices={v['id']:v['voice'] for v in stop['voices']}
            sections=sorted(stop['sections'],key=lambda x:x['start_midi'])
            lo,hi=d['compasses'][stop['division_id']]
            for note in range(lo,hi+1):
                sec=next(s for s in reversed(sections) if s['start_midi']<=note)
                for pipe in sec['pipes']:
                    v=voices[pipe['voice_id']]; row=tuple(v['values'][note]); cents=pipe['detune_cents']
                    nominal=sounding_freq(note,v['frequency_multiplier']); f=nominal*2**(cents/1200)
                    gain=pipe['gain']*pipe['note_gains'][note]*sec['gain']*stop['master_gain']*row[v['parameters'].index('outputLevel')]
                    if frequency_status(nominal) or frequency_status(f) or gain<=0: continue
                    k=hashlib.sha256(repr((v['type'],f,row)).encode()).hexdigest()
                    if k in seen: seen[k][-1]+=1
                    else: seen[k]=[k,str(path.relative_to(ROOT)),v['register'],v['type'],note,f,cents,row,1]
    return list(seen.values())


def test(c):
    key,path,name,kind,note,f,cents,row,uses=c
    e,rms=measure(kind,row,f,1729,False)
    if e is None or abs(e)>1:
        vals=[measure(kind,row,f,s,True)[0] for s in (42,7391)]
    else: vals=[None,None]
    return key,path,name,kind,note,f,cents,uses,e,rms,*vals,'measured'


def main():
    report=ROOT/'docs/upgrade'; nominal={r['id']:r for r in csv.DictReader((report/'native-tuning.csv').open())}
    jobs=cases(); pending=[]; known=[]
    for key,path,name,kind,note,f,cents,row,uses in jobs:
        if cents==0 and key in nominal:
            r=nominal[key]; known.append((key,path,name,kind,note,f,cents,uses,r['error_cents'],r['rms'],None,None,'reused nominal scan'))
        else: pending.append((key,path,name,kind,note,f,cents,row,uses))
    print(len(jobs),'unique actual configurations;',sum(j[-1] for j in jobs),'occurrences;',len(pending),'new measurements',flush=True)
    with (report/'organ-tuning.csv').open('w',newline='',encoding='utf-8') as file, ProcessPoolExecutor(max_workers=3) as pool:
        w=csv.writer(file); w.writerow(['id','organ','register','kind','midi','target_hz','detune_cents','occurrences','error_cents','rms','seed42_cents','seed7391_cents','status']);w.writerows(known)
        for result in pool.map(test,pending,chunksize=4): w.writerow(result);file.flush()
if __name__=='__main__': main()
