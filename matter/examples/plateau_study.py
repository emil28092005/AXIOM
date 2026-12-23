"""Paired annealing comparison on each disordered endpoint in the 12-stream test."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
from pathlib import Path
from hold import check,run,FIELDS

TEMPS=(29,33,37)
LIMIT=24000


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('growth',type=Path)
    parser.add_argument('out',type=Path)
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--check',action='store_true')
    mode.add_argument('--resume',action='store_true')
    parser.add_argument('--jobs',type=int,default=3,choices=range(1,17))
    args=parser.parse_args()
    with (args.growth/'outcomes.csv').open() as fp:
        rows=[r for r in csv.DictReader(fp) if not int(r['confirmed']) and float(r['density'])==.0315]
    if not rows:
        parser.error('No failed trials at density .0315')
    plan=[]
    for r in rows:
        fname=f"{r['density']}-{r['beads']}-{r['seed']}.axq"
        initial=(args.growth/fname).read_bytes()
        dest=args.out/r['seed']
        for temp in TEMPS:
            plan.append((initial,dest,temp,LIMIT))
    if not args.check:
        args.out.mkdir(parents=True,exist_ok=args.resume)
        pending=[]
        for initial,dest,temp,limit in plan:
            dest.mkdir(exist_ok=True)
            task=initial,dest,temp,limit
            if (dest/f'{temp}K.axq').exists():
                check(*task)
            else:
                log=dest/f'{temp}K.csv'
                if args.resume and log.exists():
                    log.rename(log.with_suffix('.partial'))
                pending.append(task)
        with ThreadPoolExecutor(args.jobs) as pool:
            list(pool.map(lambda p:run(*p),pending))
    table=[[p[1].name,*check(*p)] for p in plan]
    fields=['seed',*FIELDS]
    summary=args.out/'outcomes.csv'
    if args.check:
        with summary.open() as fp:
            if list(csv.reader(fp))!=[fields]+[list(map(str,row)) for row in table]:
                raise ValueError('Mismatch in branch summaries')
    else:
        with summary.open('w',newline='') as fp:
            csv.writer(fp,lineterminator='\n').writerows([fields,*table])
    confirmed=set()
    for temp in TEMPS:
        hits=[r for r in table if r[1]==temp and r[4]=='confirmed']
        confirmed.update(r[0] for r in hits)
        print(f'{temp} K    {len(hits)} / {len(rows)} confirmed. First crossings:',[r[2] for r in hits])
    print(f'At least one confirmation: {len(confirmed)} / {len(rows)}')


if __name__=='__main__':
    main()
