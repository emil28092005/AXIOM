"""Reproduce the 96-molecule isothermal-isobaric pressure scan."""
from argparse import ArgumentParser
import csv
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, astuple
from pathlib import Path
import math
import os
import struct
import subprocess
import tempfile
import zlib


HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent.parent
SAMPLE = next((f for f in (PROJECT/'sample', PROJECT/'samples', HERE/'sample')
               if (f/'layers/free/4K.axp').is_file()), PROJECT/'sample')
PROGRAM = PROJECT/'bin/axiom-isobar'
WARM = 1200
SWEEPS = 2400
# Leachman et al. (2009), Table 13. No measured density enters the run.
CONDITIONS = [
    ('T14', 14., .007884),
    ('T15', 15., .013434),
    ('T16', 16., .021548),
    ('T17', 17., .032886),
    ('T18', 18., .048148),
    ('load', 16., 1.),
]
HEADER = struct.Struct('<8sII2dQ6I3d6Q')
RECORD = struct.Struct('<5I9d288f')
N = 96
MASS = 2015.65006446 / .602214076
STAGE = {'4K':7,'hot':4}


def check(ok, label):
    if not ok:
        raise ValueError(label)


@dataclass(frozen=True)
class Task:
    name: str
    condition: str
    start: str
    T_K: float
    p_MPa: float
    P: int
    seed: int
    warm: int
    sweeps: int
    grid: str
    replica: int


def schedule():
    for grid, P, runs in [('main',128,4), ('half',64,3)]:
        for index in range(1, runs+1):
            for i, (name, T, p) in enumerate(CONDITIONS):
                if grid=='half' and i not in (0,2,4):
                    continue
                for j, start in enumerate(STAGE):
                    seed = 75000000 + 10000*P + 1000*i + 100*j + index
                    yield Task(f'{name}-{start}-{grid}-{index}', name, start, T, p, P, seed,
                               WARM, SWEEPS, grid, index)


def register(directory):
    directory.mkdir(exist_ok=True, parents=True)
    file = directory/'plan.csv'
    tasks = list(schedule())
    if file.exists():
        with file.open(newline='') as f:
            found = list(csv.reader(f))
        wanted = [list(Task.__annotations__)] + [list(map(str, astuple(t))) for t in tasks]
        check(found == wanted, f'Different protocol in {file}')
    else:
        with file.open('x', newline='') as f:
            writer = csv.writer(f, lineterminator='\n')
            writer.writerow(Task.__annotations__)
            writer.writerows(map(astuple, tasks))
    return tasks


def crc(blob):
    value=zlib.crc32(blob[:-4])
    check(value==int.from_bytes(blob[-4:],'little'),'CRC error')
    return value


def origin(path,job):
    P, T, sweeps = (256,4.2,1400) if job.start=='4K' else (16,60.,900)
    check(path.stat().st_size==124+P*N*24, f'Unexpected input size in {path}')
    data=path.read_bytes()
    magic,stage,count,_,x,y,z,t,n=struct.unpack_from('<8sIIQ4dQ',data)
    check((magic,stage,count,t,n)==(b'AXPH0001',STAGE[job.start],P,T,sweeps),'Wrong source')
    return crc(data), (x,y,z)


def binary(path,job,source,complete=True):
    size=path.stat().st_size
    base=HEADER.size+job.P*N*24
    check(base+RECORD.size+4<=size<=base+RECORD.size*(1+(job.warm+job.sweeps)//10)+4,
          f'Unexpected size in {path}')
    data=path.read_bytes()
    crc(data)
    expected,box=origin(source,job)
    header=HEADER.unpack_from(data)
    tag,N0,P,t,p,seed,a,b,stage,input_crc,done,frames,*tail=header
    check((tag,N0,P,t,p,seed,a,b,stage,input_crc)==
          (b'AXNP0001',N,job.P,job.T_K,job.p_MPa,job.seed,job.warm,job.sweeps,
           STAGE[job.start],expected),f'Conditions or source changed in {path}')
    check(done%10==0 and frames==1+done//10 and size==base+frames*RECORD.size+4
          and (done==a+b if complete else done<=a+b),f'Wrong grid in {path}')
    check(struct.unpack_from('<3d',data,base+20)==box,'Input volume changed')
    check(struct.unpack_from('<3d',data,base+(frames-1)*RECORD.size+20)==tuple(tail[:3]),
          'Final cell mismatch')
    return header,memoryview(data)[HEADER.size:base],memoryview(data)[base:-4]


def labels(root,source):
    a=source.with_name('parents.csv')
    b=root/'parents.csv'
    if a.exists():
        check(b.stat().st_size==a.stat().st_size<=20000 and b.read_bytes()==a.read_bytes(),
              'Changed labels')
    else:
        check(not b.exists(),'Unexpected labels')


def validate(directory,job,source):
    header,_,frames=binary(directory/'isobar.axn',job,source)
    labels(directory,source)
    with (directory/'isobar.csv').open() as f:
        rows=list(csv.DictReader(f))
    check(len(rows)==header[11],'Inconsistent CSV length')
    for j,d in enumerate(rows):
        i,acc,lim,fcc,hcp,x,y,z,u,k,g,c,s,p=struct.unpack_from('<5I9d',frames,j*RECORD.size)
        v=x*y*z
        truth=(i,int(i>job.warm),job.T_K,job.p_MPa,v,N/v,N/v*MASS,p,u,k,g,c,s,fcc,hcp,acc,lim)
        check(i==10*j and all(map(math.isfinite,truth)) and tuple(map(float,d.values()))==truth,
              f'Inconsistent measurements at {i} in {directory}')


def checkpoint(root,job,source):
    forced=[]
    for path in root.glob('.'+job.name+'-*/result/isobar.axn'):
        try:
            head,_,_=binary(path,job,source,False)
            labels(path.parent,source)
            forced.append((head[10],path))
        except (ValueError,OSError,struct.error):
            continue
    return max(forced,default=(0,None))


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--program',type=Path, default=PROGRAM)
    parser.add_argument('--sample',type=Path, default=SAMPLE/'layers/free')
    parser.add_argument('--jobs',type=int, default=1, choices=range(1,33))
    parser.add_argument('--only', action='append', help='Task from plan.csv, e.g. T16-hot-main-1')
    parser.add_argument('--plan', action='store_true', help='Write or check plan and exit')
    args=parser.parse_args()
    base = args.out.resolve()
    program = args.program.resolve()
    tasks = register(base)
    if args.only:
        check(set(args.only) <= {job.name for job in tasks}, 'Unknown run name')
        tasks = [job for job in tasks if job.name in args.only]
    if args.plan:
        print(len(tasks), 'planned runs')
        return
    check(program.is_file() and os.access(program,os.X_OK), 'Set --program to compiled axiom-isobar')
    for job in tasks:
        check((args.sample/(job.start+'.axp')).is_file(), 'Set --sample to the free sample folder')

    def launch(job):
        dst = base/job.name
        source = args.sample/(job.start+'.axp')
        if dst.exists():
            validate(dst,job,source)
            print('Checked',job.name,flush=True)
            return
        step,saved = checkpoint(base,job,source)
        # Leave the hidden work folder intact on interruption. Only a
        # complete, validated run is renamed into the public results tree.
        tmp = Path(tempfile.mkdtemp(prefix='.'+job.name+'-',dir=base))
        out = tmp/'result'
        if saved:
            cmd = [program,'--resume',saved,out]
            print('Resuming',job.name,'at',step,flush=True)
        else:
            cmd = [program,source,out,job.T_K,job.p_MPa,job.P,job.warm,job.sweeps,job.seed]
            print('Starting',job.name,flush=True)
        with (tmp/'progress').open('w') as stream:
            subprocess.run(list(map(str,cmd)), stdout=stream, check=True)
        validate(out,job,source)
        out.rename(dst)
        (tmp/'progress').unlink()
        tmp.rmdir()
        print('Finished',job.name,flush=True)

    with ThreadPoolExecutor(args.jobs) as pool:
        list(pool.map(launch,tasks))
    print(len(tasks),'runs ready')


if __name__ == '__main__':
    main()
