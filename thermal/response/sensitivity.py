"""Follow-up sensitivity experiment on 6 pairs of thermal end states.
Compare matched directions, targets, velocities and several distance cutoffs.
Requires AXIOM's ThermalStudy/data for a rerun. Analyse existing CSV offline.
"""
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
import csv
from math import dist, sqrt, fsum, isfinite
from pathlib import Path
from statistics import fmean, stdev
import tempfile
from response96 import World
from study import check

SAMPLES=('T165','dense')
TIMES=(0,20,60,120,160,240,320)
CUTS=(.02,.05,.10,.20,.40)
PREFIX=['sample','replica','id','direction','seed','fs','work_eV','max_residual_eV']
FIELDS=PREFIX+[f'd{i+1}_A' for i in range(96)]


def plan(base):
    todo=[]
    for rep in range(1,7):
        for k in range(6):
            index=(rep-1)*6+k
            # 37 is coprime to 96. This visits 36 distinct identities,
            # with all six directions represented in every replication.
            tracer=(13+37*index)%96+1
            for sample in SAMPLES:
                todo.append((sample,rep,tracer,k,82000000+index))
    file=base/'plan.csv'
    text='sample,replica,id,direction,seed\n'+''.join(','.join(map(str,row))+'\n' for row in todo)
    if file.exists():
        check(file.read_text()==text,'Plan mismatch')
    else:
        file.write_text(text)
    return todo


def run(args,job):
    sample,rep,marker,k,seed=job
    file=args.out/f'{sample}-{rep}-{k}.csv'
    if not file.exists() and not args.analyse:
        delta=[0,0,0]
        delta[k//2]=1000 if k%2==0 else -1000
        source=args.sample/(sample+'-main-'+str(rep))
        print('Running',*job,flush=True)
        with World(source,seed,2,args.threads) as w:
            check(w.info().initial_temperature_K==16.5 and w.info().beads==128,'Sample identity')
            w.kick(marker,delta)
            w.advance(320)
            largest=0.
            with tempfile.NamedTemporaryFile(mode='w',dir=args.out,delete=False) as out:
                rows=csv.writer(out,lineterminator='\n')
                rows.writerow(FIELDS)
                for j in range(321):
                    f=w.read(j)
                    largest=max(largest,abs(f.arm[0].residual_eV),abs(f.arm[1].residual_eV))
                    if j in TIMES:
                        distances=[dist(p,q) for p,q in zip(f.arm[0].position,f.arm[1].position)]
                        rows.writerow([*job,j,f.work_eV,largest,*distances])
            Path(out.name).replace(file)
    with file.open() as stream:
        rows=list(csv.DictReader(stream))
    check(len(rows)==len(TIMES),'Missing times')
    table={}
    for j,d in zip(TIMES,rows):
        check([d[key] for key in PREFIX[:6]]==list(map(str,(*job,j))),'Unexpected record')
        values=[float(d[key]) for key in FIELDS[8:]]
        check(all(isfinite(v) and v>=0 for v in values),'Invalid displacement')
        q=dict(tracer_A=values[marker-1],rms_A=sqrt(fsum(v*v for v in values)/96),
               work_eV=float(d['work_eV']),residual_eV=float(d['max_residual_eV']))
        for threshold in CUTS:
            q[f'count_{threshold:.2f}A']=sum(v>=threshold for v in values)
        del values[marker-1]
        q['other95_rms_A']=sqrt(fsum(v*v for v in values)/95)
        table[j]=q
    return (sample,rep,k),table


def analyse(out,data):
    print('Maximum absolute drift',max(q[320]['residual_eV'] for q in data.values()),'eV')
    with (out/'sensitivity.csv').open('w') as stream:
        writer=csv.writer(stream,lineterminator='\n')
        writer.writerow(['fs','observable','condition','mean','se_between_starts','positive_pairs','positive_starts',
                         'start1','start2','start3','start4','start5','start6'])
        for t in TIMES:
            for field in next(iter(data.values()))[t]:
                values={sample:[data[sample,rep,k][t][field] for rep in range(1,7) for k in range(6)]
                        for sample in SAMPLES}
                values['dense-T165']=[x-y for x,y in zip(values['dense'],values['T165'])]
                if field=='work_eV':
                    check(all(x==0 for x in values['dense-T165']),'Unequal work in pair')
                for name,x in values.items():
                    means=[fmean(x[i:i+6]) for i in range(0,36,6)]
                    mean=fmean(means)
                    err=stdev(means)/sqrt(6)
                    plus=sum(a>0 for a in x)
                    positive=sum(a>0 for a in means)
                    writer.writerow([t,field,name,mean,err,plus,positive,*means])
                    if t==320 and name=='dense-T165':
                        print(field,round(mean,5),'SE',round(err,5),plus,'of 36 larger,',positive,'of 6 starts')


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('out',type=Path)
    parser.add_argument('--sample',type=Path,default=Path('ThermalStudy/data'))
    parser.add_argument('--jobs',type=int,default=1,choices=range(1,17))
    parser.add_argument('--threads',type=int,default=4,choices=range(1,17))
    parser.add_argument('--plan',action='store_true')
    parser.add_argument('--analyse',action='store_true')
    args=parser.parse_args()
    args.out.mkdir(exist_ok=True,parents=True)
    jobs=plan(args.out)
    if args.plan:
        print(len(jobs),'records planned')
        return
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results=dict(pool.map(lambda row:run(args,row),jobs))
    analyse(args.out,results)


if __name__=='__main__':
    main()
