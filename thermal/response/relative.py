"""Diagnostic added after inspecting the threshold study.

Repeat the exact sensitivity runs and keep unwrapped vector displacements.
Apply the centre-of-mass subtraction at analysis time. No changes to forces,
integrator or initial conditions. Requires the original *varied* directory.
"""
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
import csv
from math import dist, fsum, hypot, isfinite, sqrt
from pathlib import Path
import tempfile

from response96 import World, N
from sensitivity import CUTS, SAMPLES, TIMES, analyse, plan
from study import check

XYZ = ['dx_A','dy_A','dz_A']
HEADER = ['fs','molecule',*XYZ]


def simulate(job, args, dest):
    sample, rep, marker, k, seed = job
    dv = [0,0,0]
    dv[k//2] = 1000 if k%2 == 0 else -1000
    source = args.sample / f'{sample}-main-{rep}'
    print('Running', *job, flush=True)
    with World(source, seed, 2, args.threads) as w:
        check(w.info().initial_temperature_K == 16.5 and w.info().beads == 128, 'Sample identity')
        w.kick(marker, dv)
        with tempfile.NamedTemporaryFile(mode='w', dir=args.out, delete=False) as out:
            rows = csv.writer(out, lineterminator='\n')
            rows.writerow(HEADER)
            for t in TIMES:
                if t:
                    w.advance(t - w.info().elapsed_fs)
                f = w.read(t)
                for i,(p,q) in enumerate(zip(f.arm[0].position, f.arm[1].position),1):
                    rows.writerow([t, i, *(b-a for a,b in zip(p,q))])
        Path(out.name).replace(dest)


def evaluate(args, job):
    sample,rep,marker,k,seed = job
    name = f'{sample}-{rep}-{k}.csv'
    dest = args.out / name
    with (args.varied/name).open() as stream:
        old = list(csv.DictReader(stream))
    check(len(old)==len(TIMES), 'Missing previous times')
    if not dest.exists() and not args.analyse:
        simulate(job, args, dest)
    with dest.open() as stream:
        rows = list(csv.DictReader(stream))
    check(len(rows)==N*len(TIMES), 'Missing vectors')
    table = {}
    for j,t in enumerate(TIMES):
        original = old[j]
        check(tuple(original[f] for f in ('sample','replica','id','direction','seed','fs'))
              == tuple(map(str, (*job,t))), 'Pair metadata')
        vectors = []
        for i,row in enumerate(rows[j*N:(j+1)*N],1):
            check(row['fs']==str(t) and row['molecule']==str(i), 'Vector labels')
            v = tuple(float(row[f]) for f in XYZ)
            check(all(isfinite(d) for d in v), 'Non-finite displacement')
            check(abs(hypot(*v)-float(original[f'd{i}_A']))<1e-10, 'Does not reproduce the original run')
            vectors.append(v)
        drift = [fsum(col)/N for col in zip(*vectors)]
        prediction = [0.,0.,0.]
        prediction[k//2] = (.01 if k%2==0 else -.01)*t/N
        residual = dist(drift,prediction)
        check(residual<1.e-10, 'Centre of mass disagrees with impulse')
        values = [dist(v,drift) for v in vectors]
        q = dict(tracer_A=values[marker-1], rms_A=sqrt(fsum(v*v for v in values)/N),
                 com_A=hypot(*drift), com_error_A=residual, work_eV=float(original['work_eV']),
                 residual_eV=float(original['max_residual_eV']))
        for threshold in CUTS:
            q[f'count_{threshold:.2f}A']=sum(v>=threshold for v in values)
        del values[marker-1]
        q['other95_rms_A']=sqrt(fsum(v*v for v in values)/(N-1))
        table[t]=q
    return (sample,rep,k),table


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('out',type=Path)
    parser.add_argument('--varied',type=Path,default=Path('varied'))
    parser.add_argument('--sample',type=Path,default=Path('ThermalStudy/data'))
    parser.add_argument('--jobs',type=int,default=1,choices=range(1,17))
    parser.add_argument('--threads',type=int,default=4,choices=range(1,17))
    parser.add_argument('--analyse',action='store_true')
    args=parser.parse_args()
    args.out.mkdir(exist_ok=True,parents=True)
    check(args.out.resolve()!=args.varied.resolve(), 'Specify a separate directory for vector data')
    jobs=plan(args.out)
    check((args.out/'plan.csv').read_bytes()==(args.varied/'plan.csv').read_bytes(), 'Plan mismatch')
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        data=dict(pool.map(lambda row:evaluate(args,row),jobs))
    check(len(data)==len(SAMPLES)*36, 'Missing pair')
    analyse(args.out,data)
    worst=max(v['com_error_A'] for run in data.values() for v in run.values())
    print('Checked', len(data)*len(TIMES)*N, 'individual distances. Largest centre-of-mass error (A)',worst)


if __name__=='__main__':
    main()
