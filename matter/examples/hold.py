"""Resume a saved para-H2 cell at one or more fixed temperatures.

Each branch starts with the same coordinates, path fluctuations, particle
labels and generator state. The branches are NOT independent samples.
The order threshold is applied to means of ten observations. The first
crossing triggers two more tests, after 500 and 1000 sweeps at 21 K.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
import math
from pathlib import Path
import statistics
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from axiom import Cryo

TEMPERATURES = (23,25,27,29,31,33,35,37)
COLUMNS = ['sweeps','T','I','Q','U_K','energy_K','bragg','q6']
FIELDS = ['temperature_K','first_hit','sweeps','status','mean_bragg','mean_q6']


def ordered(row):
    return min(row[2],row[3]) > .35


def block(q, total):
    points=[]
    for _ in range(10):
        q.step(10)
        s=q.sample
        points.append((s.bragg,s.q6,s.potential_K,s.energy_K))
    mean=tuple(map(statistics.mean,zip(*points)))
    return (total,int(s.temperature),*mean,s.bragg,s.q6)


def hold(q, temp, limit, write, start_at=0):
    """Continue q in place. A resumed interval must start at a block boundary."""
    if start_at:
        if start_at%100 or q.sample.sweeps!=start_at or q.config.temperature!=temp:
            raise ValueError('Branch and measurement counter disagree')
    else:
        q.bath(temp)
    for count in range(start_at+100,limit+1,100):
        row=block(q,count)
        write(row)
        if ordered(row):
            q.bath(21)
            valid=True
            for extra in range(100,1100,100):
                row=block(q,count+extra)
                write(row)
                if extra in (500,1000) and not ordered(row):
                    valid=False
            return count,'confirmed' if valid else 'lost'
    return 0,'missing'


def run(start, out, temp, limit):
    with Cryo.from_checkpoint(start) as q, (out/f'{temp}K.csv').open('x',newline='') as fp:
        data=csv.writer(fp,lineterminator='\n')
        data.writerow(COLUMNS)
        count,status=hold(q,temp,limit,data.writerow)
        q.save(out/f'{temp}K.axq')
        print(f'{temp} K    {count or limit} sweeps    {status}',flush=True)


def check(start,out,temp,limit):
    with (out/f'{temp}K.csv').open() as fp:
        reader=csv.reader(fp)
        if next(reader,None)!=COLUMNS:
            raise ValueError(f'Bad header at {temp} K')
        data=[list(map(float,row)) for row in reader]
    first=None
    for i,r in enumerate(data):
        expected = 21 if first is not None else temp
        if (len(r)!=len(COLUMNS) or not all(map(math.isfinite,r))
                or r[:2]!=[100*(i+1),expected] or not all(0<=r[k]<=1 for k in (2,3,6,7))):
            raise ValueError(f'Bad data row {i+1} at {temp} K')
        if first is None and ordered(r):
            first=i+1
    if first is None:
        status='missing'
        expected=limit
    else:
        expected=first*100+1000
        if expected>limit+1000 or len(data)!=first+10:
            raise ValueError(f'Wrong confirmation interval at {temp} K')
        status='confirmed' if ordered(data[-6]) and ordered(data[-1]) else 'lost'
    if len(data)*100!=expected:
        raise ValueError(f'Missing measurements at {temp} K')
    with Cryo.from_checkpoint(start) as source, Cryo.load(out/f'{temp}K.axq') as end:
        a,b=source.sample,end.sample
        if (list(a.proton)!=list(b.proton) or list(a.electron)!=list(b.electron)
                or source.config.seed!=end.config.seed or a.box!=b.box or a.beads!=b.beads
                or b.temperature!=data[-1][1] or b.sweeps!=(1000 if first else limit)
                or abs(b.bragg-data[-1][6])>1.e-10 or abs(b.q6-data[-1][7])>1.e-10):
            raise ValueError(f'Bad final state at {temp} K')
    return [temp,(first or 0)*100,expected,status,*data[-1][2:4]]


def scan(start, out, temps=TEMPERATURES, limit=24000, jobs=3, verify_only=False):
    if not verify_only:
        out.mkdir(parents=True,exist_ok=False)
        (out/'start.axq').write_bytes(start)
        with ThreadPoolExecutor(jobs) as pool:
            list(pool.map(lambda t:run(start,out,t,limit),temps))
    elif (out/'start.axq').read_bytes()!=start:
        raise ValueError('Different initial state')
    summary=[check(start,out,t,limit) for t in temps]
    path=out/'holds.csv'
    if not verify_only:
        with path.open('w',newline='') as fp:
            writer=csv.writer(fp,lineterminator='\n')
            writer.writerow(FIELDS)
            writer.writerows(summary)
    else:
        with path.open() as fp:
            if list(csv.reader(fp))!=[FIELDS]+[list(map(str,row)) for row in summary]:
                raise ValueError('Branch summary mismatch')
    return [r[0] for r in summary if r[3]=='confirmed']


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path,help='An existing AXQ file')
    parser.add_argument('out',type=Path,help='A new directory (existing with --check)')
    parser.add_argument('--temperatures',nargs='+',type=int,default=TEMPERATURES,metavar='K')
    parser.add_argument('--sweeps',type=int,default=24000)
    parser.add_argument('--jobs',type=int,choices=range(1,17),default=3)
    parser.add_argument('--check',action='store_true',help='Only check saved measurements and AXQ states')
    args=parser.parse_args()
    if args.sweeps%100 or not 100<=args.sweeps<=1000000:
        parser.error('Use a multiple of 100 between 100 and 1000000')
    if len(set(args.temperatures))!=len(args.temperatures) or not all(3<=t<=80 for t in args.temperatures):
        parser.error('Use distinct integer temperatures in [3,80] K')
    if not args.check and args.out.exists():
        parser.error('Use a new directory')
    with Cryo.load(args.source) as source:
        start=source.checkpoint()
    hits=scan(start,args.out,args.temperatures,args.sweeps,args.jobs,args.check)
    print('Confirmed holds at (K):',hits or 'none')


if __name__=='__main__':
    main()
