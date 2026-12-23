"""Run a predeclared plan of repeated thermal cycles with no position resets.

Given an untouched plan.csv, run in a new directory. Rerunning the same
plan in that directory skips completed checkpoints. In --check mode, read
only the summaries and final states, without running any simulations.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
import csv
from pathlib import Path
import statistics
import sys
from crystal import Cryo, SCHEDULE, load_feed

FIELDS = 'iteration,stage,temperature_K,steps,bragg,q6,energy_K,pressure_MPa,mean_bragg,mean_q6'.split(',')
KEYS = ['stream','seed','beads','density','max_cycles']


def spec(row):
    density, beads, seed, cap = float(row['density']),int(row['beads']),int(row['seed']),int(row['max_cycles'])
    if (beads not in (8,16,32,64,128,256) or not .018<=density<=.034
            or not 1<=cap<=48 or not 0<=seed<1<<64):
        raise ValueError(f'Bad growth plan row {row}')
    return density, beads, seed, cap


def files(row, directory):
    d,b,seed,_=spec(row)
    name = f'{d}-{b}-{seed}'
    return (directory/(name+'.csv'), directory/(name+'.axq'))


def run(row, feed, directory):
    d,b,seed,cap=spec(row)
    log, final=files(row,directory)
    if final.exists():
        return
    with ExitStack() as stack, log.open('w',newline='') as fp:
        cells,gas=load_feed(feed,stack)
        q=stack.enter_context(Cryo(60,b,d,seed,False,cells,gas))
        data=csv.writer(fp,lineterminator='\n')
        data.writerow(FIELDS)
        total=0

        def step(temp,n,stage):
            nonlocal total
            q.bath(temp)
            q.step(n-100)
            values=[]
            for _ in range(10):
                q.step(10)
                s=q.sample
                values.append([s.bragg,s.q6])
            total+=n
            avg=list(map(statistics.mean,zip(*values)))
            data.writerow([k,stage,temp,total,s.bragg,s.q6,s.energy_K,s.pressure_MPa,*avg])
            fp.flush()
            return min(avg)>.35

        for k in range(1,cap+1):
            for i,(temp,n) in enumerate(SCHEDULE[:4],1):
                signal=step(temp,n,i)
            if signal and step(21,500,5):
                break
        q.save(final)


def check(row, directory):
    d,b,seed,cap=spec(row)
    path, final=files(row,directory)
    with path.open() as fp:
        log=list(csv.DictReader(fp))
    index, total, candidate, held=0,0,False,False
    for cycle in range(1,cap+1):
        for stage,(temp,count) in enumerate(SCHEDULE[:4]+((21,500),),1):
            if stage==5 and not candidate:
                break
            r=log[index]
            index+=1
            total+=count
            if (int(r['iteration']),int(r['stage']),float(r['temperature_K']),int(r['steps']))!=(cycle,stage,temp,total):
                raise ValueError(f'Inconsistent schedule in {path}')
            candidate=min(float(r['mean_bragg']),float(r['mean_q6']))>.35
            if stage==5:
                held=candidate
        if held:
            break
    if index!=len(log):
        raise ValueError(f'Unexpected continuation in {path}')
    with Cryo.load(final) as q:
        s=q.sample
        if (s.beads!=b or q.config.seed!=seed or abs(s.temperature-21)>.0001 or
                abs(32/s.box**3-d)>1.e-10 or abs(s.bragg-float(r['bragg']))>1.e-10 or
                abs(s.q6-float(r['q6']))>1.e-10 or sorted(s.proton)!=list(range(1,65)) or
                sorted(s.electron)!=list(range(1,65))):
            raise ValueError(f'Inconsistent checkpoint {final}')
    return [row[k] for k in KEYS]+[int(held),cycle,total,r['mean_bragg'],r['mean_q6']]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('feed',type=Path)
    parser.add_argument('plan',type=Path)
    parser.add_argument('out',type=Path)
    parser.add_argument('--jobs',type=int,default=3,choices=range(1,17))
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    with args.plan.open() as fp:
        tasks=list(csv.DictReader(fp))
    if not tasks or len({files(row,args.out) for row in tasks})!=len(tasks):
        parser.error('Plan must have at least one entry, and distinct streams for each setup')
    manifest=args.out/'plan.csv'
    if not args.check:
        args.out.mkdir(exist_ok=True,parents=True)
        if manifest.exists() and manifest.read_bytes()!=args.plan.read_bytes():
            parser.error('Use a new folder for a different plan')
        if not manifest.exists():
            manifest.write_bytes(args.plan.read_bytes())
        with ThreadPoolExecutor(args.jobs) as pool:
            list(pool.map(lambda row: run(row,args.feed,args.out),tasks))
    results=[check(row,args.out) for row in tasks]
    for density in sorted(set(r[3] for r in results)):
        group=[r for r in results if r[3]==density]
        successes=[r[6] for r in group if r[5]]
        print(f'{density}  ordered {len(successes)}/{len(group)}, cycles {successes}')
    fields=KEYS+['confirmed','cycles','sweeps','mean_bragg','mean_q6']
    if not args.check:
        with (args.out/'outcomes.csv').open('w',newline='') as fp:
            w=csv.writer(fp,lineterminator='\n')
            w.writerow(fields)
            w.writerows(results)
    elif (args.out/'outcomes.csv').is_file():
        with (args.out/'outcomes.csv').open() as fp:
            if list(csv.reader(fp))!=[fields]+[list(map(str,row)) for row in results]:
                raise ValueError('Outcome table disagrees with measurements')


if __name__=='__main__':
    main()
