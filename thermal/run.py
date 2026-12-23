"""Reproduce the fixed-density 96-molecule ensembles with an AXIOM build."""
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

ROOT = Path(__file__).resolve().parent
PROJECT = ROOT.parent
SAMPLE = next((f for f in (PROJECT/'sample', PROJECT/'samples', ROOT/'sample')
               if (f/'layers/free/4K.axp').is_file()), PROJECT/'sample')
PROGRAM = PROJECT/'bin/axiom-thermal'
WARM = 1000
SWEEPS = 2400
REPLICAS = 6

# The first five (T, number density) pairs come from Prisk et al., Table I.
# Inputs only. Experimental energies/displacements are read by analyse.py.
CONDITIONS = [
    ('T050', 5.0, .0261, 256, '4K'),
    ('T084', 8.4, .0261, 128, '4K'),
    ('T100', 10., .0260, 128, '4K'),
    ('T127', 12.7, .0259, 128, '4K'),
    ('T165', 16.5, .0223, 128, '4K'),
    ('dense', 16.5, .0259, 128, '4K'),
    ('restart', 16.5, .0223, 128, 'hot'),
]
HEADER = struct.Struct('<8sII4dQII')
N = 96


def check(ok, label):
    if not ok:
        raise ValueError(label)


@dataclass(frozen=True)
class Task:
    name: str
    condition: str
    start: str
    T_K: float
    n_A3: float
    P: int
    seed: int
    warm: int
    sweeps: int
    grid: str
    replica: int


def schedule():
    for grid, ratio, runs in [('main', 1, REPLICAS), ('half', 2, 4)]:
        for index in range(1, runs+1):
            for i, (name, T, n, P, start) in enumerate(CONDITIONS):
                if grid == 'half' and start != '4K':
                    continue
                seed = 62000000 + 100000 * ratio + 100 * i + index
                yield Task(f'{name}-{grid}-{index}', name, start, T, n, P//ratio, seed,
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


def binary(file, job, final):
    target = b'AXTP0001' if final else b'AXTV0001'
    frames = (job.warm + job.sweeps)//10 + 1
    length = N * 24 * job.P if final else (4 + 24*N) * frames
    total = length + 4 + HEADER.size
    check(file.stat().st_size == total, f'Unexpected file size in {file}')
    with file.open('rb') as f:
        b = f.read(total+1)
    check(len(b) == total and zlib.crc32(b[:-4]) == int.from_bytes(b[-4:], 'little'),
          f'CRC error in {file}')
    tag, count, P, x,y,z,t,seed,a,d = HEADER.unpack_from(b)
    check((tag,count,P,t,seed,a,d) == (target,N,job.P,job.T_K,job.seed,job.warm,job.sweeps)
          and all(math.isfinite(v) and 10 < v < 32 for v in (x,y,z))
          and abs(x*y*z*job.n_A3-N) < 1.e-9, f'Inconsistent run in {file}')
    return (x,y,z), memoryview(b)[HEADER.size:-4]


def validate(directory, job):
    binary(directory/'frames.axtv', job, False)
    binary(directory/'last.axt', job, True)
    with (directory/'run.csv').open() as f:
        data = list(csv.DictReader(f))
    check(len(data) == 1 + (job.warm + job.sweeps)//10, 'Wrong journal length')
    for j,d in enumerate(data):
        check((int(d['sweep']),int(d['measured'])) == (j*10,int(j*10>job.warm)),
              f'Bad time grid in {directory}')
    with (directory/'radial.csv').open() as f:
        check(len(list(csv.DictReader(f))) == 128, f'Incomplete radial histogram in {directory}')


def checkpoint(root, job, source):
    """Reuse the furthest intact pause of the same job after a batch interruption."""
    found = []
    for path in root.glob('.'+job.name+'-*/result/continue.axr'):
        if not path.is_file() or not 108 < path.stat().st_size <= 64000000:
            continue
        blob = path.read_bytes()
        if zlib.crc32(blob[:-4])!=int.from_bytes(blob[-4:],'little'):
            continue
        tag,n,p,x,y,z,t,seed,a,b = HEADER.unpack_from(blob)
        if ((tag,n,p,t,seed,a,b)!=(b'AXTR0001',N,job.P,job.T_K,job.seed,job.warm,job.sweeps)
                or abs(x*y*z*job.n_A3-N)>1.e-9):
            continue
        step,crc,rho = struct.unpack_from('<IId',blob,HEADER.size)
        other = path.with_name('source.axp')
        if (rho==job.n_A3 and step<=a+b and step%10==0 and other.is_file()
                and other.stat().st_size==source.stat().st_size<=1000000
                and other.read_bytes()==source.read_bytes()
                and zlib.crc32(source.read_bytes()[:-4])==crc):
            found.append((step,path))
    return max(found,default=(0,None))


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--program',type=Path, default=PROGRAM)
    parser.add_argument('--sample',type=Path, default=SAMPLE/'layers/free')
    parser.add_argument('--jobs',type=int, default=1, choices=range(1,33))
    parser.add_argument('--only', action='append', help='Task from plan.csv, e.g. T165-main-1')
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
    check(program.is_file() and os.access(program,os.X_OK), 'Set --program to compiled axiom-thermal')
    for job in tasks:
        check((args.sample/(job.start+'.axp')).is_file(), 'Set --sample to the free sample folder')

    def launch(job):
        dst = base/job.name
        if dst.exists():
            validate(dst, job)
            print('Checked',job.name,flush=True)
            return
        source = args.sample/(job.start+'.axp')
        step,saved = checkpoint(base,job,source)
        # Leave the hidden work folder intact on interruption. Only a
        # complete, validated run is renamed into the public results tree.
        tmp = Path(tempfile.mkdtemp(prefix='.'+job.name+'-',dir=base))
        out = tmp/'result'
        if saved:
            cmd = [program,'--resume',saved,out]
            print('Resuming',job.name,'at',step,flush=True)
        else:
            cmd = [program,source,out,job.T_K,job.n_A3,job.P,job.warm,job.sweeps,job.seed,'--watch']
            print('Starting',job.name,flush=True)
        with (tmp/'progress').open('w') as stream:
            subprocess.run(list(map(str,cmd)), stdout=stream, check=True)
        validate(out,job)
        for name in ('monitor.axt','source.axp'):
            (out/name).unlink(missing_ok=True)
        out.rename(dst)
        (tmp/'progress').unlink()
        tmp.rmdir()
        print('Finished',job.name,flush=True)

    with ThreadPoolExecutor(args.jobs) as pool:
        list(pool.map(launch,tasks))
    print(len(tasks),'runs ready')


if __name__ == '__main__':
    main()
