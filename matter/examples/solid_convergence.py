"""PIMC comparison of kinetic estimators and time slicing in a prepared FCC solid."""
import argparse
import csv
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import math
import statistics
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from axiom import Cryo

metrics = ['energy_K', 'kinetic_K', 'thermo_K', 'potential_K', 'pressure_MPa', 'radius_A',
           'bragg', 'moves', 'bridges']


def simulate(key):
    beads, seed, warmup, n = key
    with Cryo(4.2, beads, .0261, seed, True) as q:
        q.step(warmup)
        series = []
        for _ in range(n):
            q.step(10)
            sample = q.sample
            series.append([getattr(sample, attr) for attr in metrics])
    values = tuple(map(statistics.mean, zip(*series)))
    return (beads, seed, warmup, n, *values)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--jobs', type=int, default=1)
    parser.add_argument('--warmup', type=int, default=600)
    parser.add_argument('--measurements', type=int, default=200)
    parser.add_argument('--runs', type=int, default=4)
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    if args.runs < 2 or args.measurements < 1:
        parser.error('Choose at least two runs and one measurement')
    with ThreadPoolExecutor(max_workers=args.jobs) as executor, \
            (args.out / 'solid-replicas.csv').open('w', newline='') as fp, \
            (args.out / 'solid-convergence.csv').open('w', newline='') as table:
        writer = csv.writer(fp, lineterminator='\n')
        summary = csv.writer(table, lineterminator='\n')
        writer.writerow(['beads', 'seed', 'warmup', 'samples'] + metrics)
        summary.writerow(['beads', 'runs'] + [s for col in metrics for s in (col, 'sem_'+col)])
        for p in (1, 16, 32, 64, 128, 256):
            data = list(executor.map(simulate, ((p, 124+255*i, args.warmup, args.measurements)
                                                for i in range(args.runs))))
            writer.writerows(data)
            row = [p, len(data)]
            for values in list(zip(*data))[4:]:
                row += [statistics.mean(values), statistics.stdev(values)/math.sqrt(len(data))]
            summary.writerow(row)
            table.flush()
            fp.flush()
            print(f'P={p:3} E={row[2]:.3f} +/- {row[3]:.3f} K, K_cv={row[4]:.3f}, '
                  f'K_th={row[6]:.3f} K, Bragg={row[14]:.3f}', flush=True)


if __name__ == '__main__':
    main()
