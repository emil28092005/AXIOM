"""Matched velocity draws for a local impulse on H2 number 22.

Geometry is fixed per condition, not resampled. This makes the comparison
sensitive specifically to velocity initialization. No trajectory selection.
"""
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
import csv
from math import isfinite
from pathlib import Path
from statistics import fmean,stdev
import tempfile
from pulse96 import stats
from response96 import World

CASES=('T165','dense','T127')
SEEDS=range(790011,790023)
FIELDS=('condition','seed','fs','work_eV','tracer_A','maximum_A','rms_A','over_0.05A','error0_eV','error1_eV')
ROOT=Path(__file__).parent
DATA=ROOT.parent/'view/data' if (ROOT.parent/'view/data').is_dir() else ROOT/'data'


def check(ok,why):
    if not ok:
        raise ValueError(why)


def simulate(base,data,condition,seed,threads,analyse):
    source=data/(condition+'-main-1')
    file=base/f'{condition}-{seed}.csv'
    if not file.exists() and not analyse:
        print('Running',condition,seed,flush=True)
        with World(source,seed,2,threads) as w:
            expected=12.7 if condition=='T127' else 16.5
            check(w.info().initial_temperature_K==expected,'Unexpected start')
            w.kick(22,(1000,0,0))
            w.advance(320)
            with tempfile.NamedTemporaryFile(mode='w',dir=base,delete=False) as out:
                rows=csv.writer(out,lineterminator='\n')
                rows.writerow(FIELDS)
                for j in range(321):
                    f=w.read(j)
                    rows.writerow((condition,seed,j,f.work_eV,*stats(f,21),*(a.residual_eV for a in f.arm)))
            Path(out.name).replace(file)
    with file.open() as stream:
        result=list(csv.DictReader(stream))
    check(len(result)==321,'Incomplete record')
    for j,row in enumerate(result):
        check((row['condition'],int(row['seed']),int(row['fs']))==(condition,seed,j),'Frame metadata')
        check(all(isfinite(float(row[k])) for k in FIELDS[3:]),'Missing value')
        check(0<=int(row['over_0.05A'])<=96 and 0<=float(row['tracer_A'])<=float(row['maximum_A']),
              'Invalid response')
    return result


def summarize(series,base):
    largest=max(abs(float(d[k])) for rows in series.values() for d in rows for k in FIELDS[-2:])
    for s in SEEDS:
        check(series['T165',s][0]['work_eV']==series['dense',s][0]['work_eV'],'Unmatched velocities')
    print('Max absolute drift',largest,'eV')
    # Additional diagnostic chosen after looking at the threshold counts.
    # Excluding the tracer distinguishes "more centres affected" from
    # a larger average displacement among the other 95.
    for values in series.values():
        for row in values:
            other = (96*float(row['rms_A'])**2-float(row['tracer_A'])**2)/95
            row['other95_rms_A'] = max(0.,other)**.5
    with (base/'response-summary.csv').open('w') as stream:
        wr=csv.writer(stream,lineterminator='\n')
        wr.writerow(['fs','observable','condition','runs','mean','sd','se','minimum','maximum','positive'])
        for j in [0,20,60,80,120,160,240,320]:
            for field in (*FIELDS[3:-2],'other95_rms_A'):
                data={key:[float(series[key,s][j][field]) for s in SEEDS] for key in CASES}
                for key in ('dense','T127'):
                    data[key+'-T165']=[x-y for x,y in zip(data[key],data['T165'])]
                for name,values in data.items():
                    n=len(values)
                    mean,sd=fmean(values),stdev(values)
                    plus=sum(x>0 for x in values)
                    wr.writerow([j,field,name,n,mean,sd,sd/n**.5,min(values),max(values),plus])
                    if j==320 and field in ('tracer_A','over_0.05A','rms_A'):
                        print(field,name,round(mean,4),'SE',round(sd/n**.5,4),'positive',plus)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('out',type=Path)
    parser.add_argument('--sample',type=Path,default=DATA)
    parser.add_argument('--jobs',type=int,default=1,choices=range(1,17))
    parser.add_argument('--threads',type=int,default=4,choices=range(1,17))
    parser.add_argument('--analyse',action='store_true',help='Only read existing CSV (no library required)')
    args=parser.parse_args()
    base=args.out
    base.mkdir(exist_ok=True,parents=True)
    jobs=[(c,s) for s in SEEDS for c in CASES]
    plan='condition,seed,molecule,delta_x_m_s,fs,substeps\n'+''.join(
        f'{c},{s},22,1000,320,2\n' for c,s in jobs)
    if (base/'plan.csv').exists():
        check((base/'plan.csv').read_text()==plan,'Plan mismatch')
    else:
        (base/'plan.csv').write_text(plan)
    def one(pair):
        return simulate(base,args.sample,*pair,args.threads,args.analyse)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        series=dict(zip(jobs,pool.map(one,jobs)))
    summarize(series,base)


if __name__=='__main__':
    main()
