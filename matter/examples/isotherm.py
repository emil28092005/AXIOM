"""Release a self-assembled para-H2 cell and measure its volume at 4.2 K.

The cubic cell is constrained to 0.018..0.034 molecules/A^3. NPT moves
translate full rings according to their centroid. They neither stretch the
intramolecular bond nor represent real-time motion. Run --study to compare
several pressures and path discretizations from the very same configuration.
"""
import argparse
import base64
import csv
from concurrent.futures import ThreadPoolExecutor
from itertools import groupby
import json
import math
from pathlib import Path
import statistics
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from axiom import Cryo

MPA = .101325
WIDTH = .042
N = 32
MOLAR = .602214076 / N  # A^3 per simulation cube -> cm^3/mol
FIELDS = ['molar_cm3', 'energy_K', 'kinetic_K', 'thermo_K', 'pressure_MPa', 'bragg', 'q6',
          'radius_A', 'accepted', 'limited', 'bulk_modulus_MPa']
RAW = ['temperature_K', 'beads', 'target_MPa', 'step', 'box_A', 'molar_cm3',
       'var_volume_A6'] + FIELDS[1:-1]


def batch(q, t, p, step, n=10):
    obs = q.isobaric(n, p, WIDTH)
    s = q.sample
    return (t, s.beads, p, step, s.box, obs.mean_volume_A3 * MOLAR, obs.variance_volume_A6,
            s.energy_K, s.kinetic_K, s.thermo_K, s.pressure_MPa, s.bragg, s.q6, s.radius_A,
            obs.accepted/n, obs.limited/n)


def change(q, t, beads):
    q.bath(t)
    while q.config.beads < beads:
        q.refine()


def release(start, out, journal=None):
    state,rows=journal.resume_pressure(start) if journal else (start,[])
    with Cryo.from_checkpoint(state) as q, (out/'release.csv').open('w', newline='') as fp:
        log = csv.writer(fp, lineterminator='\n')
        log.writerow(RAW)
        a = q.sample
        print(f'Start: {a.box**3*MOLAR:.4f} cm^3/mol   I111={a.bragg:.5f}   Q6={a.q6:.5f}', flush=True)
        log.writerows(rows)
        done=len(rows)*10
        offset=0
        for t, beads, count in [(12, 64, 200), (6, 128, 400), (4.2, 256, 1400)]:
            previous=max(0,done-offset)
            offset+=count
            if previous>=count:
                continue
            if previous==0:
                change(q, t, beads)
            for i in range(previous+10, count+1, 10):
                row = batch(q, t, MPA, i)
                log.writerow(row)
                rows.append(row)
                if journal:
                    journal.release(q,rows)
            s = q.sample
            print(f'T={t} K   P={beads}   Vm={s.box**3*MOLAR:.4f} cm^3/mol   '
                  f'I111={s.bragg:.5f}   Q6={s.q6:.5f}', flush=True)
            if list(a.proton) != list(s.proton) or list(a.electron) != list(s.electron):
                raise ValueError('Lost molecular identity')
            fp.flush()
        q.save(out/'expanded.axq')
        medium(rows, out/'medium.axv')


def statistics_for(data):
    # Every row combines the same number of sweeps. Include within-batch
    # fluctuations when pooling variances (law of total variance).
    columns = list(zip(*data))
    v = [x/MOLAR for x in columns[5]]
    mean = statistics.mean(v)
    variance = statistics.mean(columns[6]) + statistics.pvariance(v)
    bulk = 13.80649 * 4.2 * mean / variance
    return [mean*MOLAR] + [statistics.mean(c) for c in columns[7:]] + [bulk]


def medium(samples, path):
    """Match the short on-screen estimate, with the same 400 discarded sweeps."""
    if len(samples) < 140 or any((r[0],r[1],r[2]) != (4.2,256,MPA) for r in samples[-140:]):
        raise ValueError('Need 140 equal batches at 4.2 K and one atmosphere')
    result = dict(zip(FIELDS,statistics_for(samples[-100:])))
    if result['limited']:
        raise ValueError('Density boundary reached, cannot estimate the modulus reliably')
    with path.open('w',newline='') as fp:
        log=csv.writer(fp,lineterminator='\n')
        log.writerow(['pressure_target_MPa','beads','runs','molar_cm3','bulk_modulus_MPa',
                      'temperature_K','measured_sweeps'])
        log.writerow([MPA,256,1,result['molar_cm3'],result['bulk_modulus_MPa'],4.2,1000])


def study(args, start):
    cache = args.out/'chains'
    cache.mkdir(exist_ok=True)
    keys = [(p, b, 741+1039*i) for p,b in
            [(MPA,64),(MPA,128),(MPA,256),(0.,256),(10.,256),(30.,256),(50.,256)]
            for i in range(args.runs)]

    def replica(key):
        p, beads, seed = key
        path = cache / f'{p:g}-{beads}-{seed}.csv'
        if not path.exists():
            tmp = path.with_suffix('.tmp')
            progress = path.with_suffix('.resume')
            state, completed, rows = start, 0, []
            if progress.exists():
                snap = json.loads(progress.read_text())
                state = base64.b64decode(snap['state'], validate=True)
                completed, rows = snap['completed'], snap['rows']

            def keep(world):
                obj = dict(completed=completed, rows=rows,
                           state=base64.b64encode(world.checkpoint()).decode('ascii'))
                tmp.write_text(json.dumps(obj, allow_nan=False))
                tmp.replace(progress)

            with Cryo.from_checkpoint(state) as q:
                if completed == 0:
                    q.reseed(seed)
                elif q.config.seed != seed:
                    raise ValueError(f'Bad stream in {progress}')
                end = 0
                for t, b, n in [(12,64,200), (6,min(beads,128),400), (4.2,beads,args.warmup)]:
                    if completed == end:
                        change(q,t,b)
                    end += n
                    while completed < end:
                        count = min(150, end-completed)
                        q.isobaric(count,p,WIDTH)
                        completed += count
                        keep(q)
                for i in range(len(rows)+1, args.measurements+1):
                    rows.append(batch(q,4.2,p,10*i))
                    if i % 20 == 0:
                        keep(q)
            with tmp.open('w', newline='') as fp:
                writer = csv.writer(fp, lineterminator='\n')
                writer.writerow(RAW)
                writer.writerows(rows)
            tmp.replace(path)
            progress.unlink(missing_ok=True)
        with path.open() as fp:
            reader = csv.reader(fp)
            if next(reader, None) != RAW:
                raise ValueError(f'Bad pressure header in {path}')
            data = [list(map(float,r)) for r in reader]
        if len(data) != args.measurements or any(r[:3]!=[4.2,beads,p] for r in data):
            raise ValueError(f'Bad measurements in {path}')
        return list(key) + statistics_for(data)

    with ThreadPoolExecutor(max_workers=args.jobs) as pool, \
            (args.out/'volume-replicas.csv').open('w', newline='') as fp, \
            (args.out/'isotherm.csv').open('w', newline='') as summary:
        table, stats = (csv.writer(f, lineterminator='\n') for f in (fp,summary))
        table.writerow(['pressure_target_MPa','beads','seed']+FIELDS)
        stats.writerow(['pressure_target_MPa','beads','runs']+
                       [key for field in FIELDS for key in (field, 'sem_'+field)])
        for label, rows in groupby(pool.map(replica, keys), key=lambda r:r[:2]):
            data = list(rows)
            table.writerows(data)
            row = label+[len(data)]
            for col in list(zip(*data))[3:]:
                row += [statistics.mean(col), statistics.stdev(col)/math.sqrt(len(data))]
            stats.writerow(row)
            fp.flush()
            summary.flush()
            print(f'p={label[0]:.6g} MPa   P={label[1]}   Vm={row[3]:.5f} +/- {row[4]:.5f} '
                  f'cm^3/mol   B_T={row[-2]:.2f} MPa', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('crystal', type=Path)
    parser.add_argument('out', type=Path)
    parser.add_argument('--study', action='store_true', help='Seven ensembles, several independent streams')
    parser.add_argument('--jobs', type=int, default=1)
    types = parser.add_argument_group('Study settings')
    types.add_argument('--runs', type=int, default=6)
    types.add_argument('--warmup', type=int, default=800, help='Additional sweeps at 4.2 K')
    types.add_argument('--measurements', type=int, default=320, help='Batches of ten sweeps')
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    with Cryo.load(args.crystal) as q:
        if q.config.beads not in (8,16,32,64):
            parser.error('Choose a quantum sample with 8 to 64 beads')
        start = q.checkpoint()
    if args.study:
        if min(args.runs,args.warmup,args.measurements) < 2:
            parser.error('Use at least two streams, warmup sweeps and measurements')
        meta = args.out/'study.json'
        ref = args.out/'source.axq'
        setup = dict(runs=args.runs, warmup=args.warmup, measurements=args.measurements,
                     width=WIDTH, temperature_K=4.2, format=1)
        if meta.exists():
            if json.loads(meta.read_text()) != setup or ref.read_bytes()!=start:
                parser.error('Choose a new output directory for a different configuration')
        else:
            if (args.out/'chains').exists():
                parser.error('Choose a new output directory')
            ref.write_bytes(start)
            meta.write_text(json.dumps(setup, indent=2)+'\n')
        study(args,start)
    else:
        release(start,args.out)


if __name__ == '__main__':
    main()
