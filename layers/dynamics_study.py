"""Independent thermal velocities at fixed positions, layer and stiffness."""
from argparse import ArgumentParser
import csv
from concurrent.futures import ThreadPoolExecutor
from collections import Counter
import math
from pathlib import Path

from slip import Drive


def simulate(spec):
    path, seed, angle, r = spec
    with Drive(path, seed) as s:
        s.push(2, angle, 3)
        f = s.step(240, r)
        peak = max(abs(a.drift_eV) for a in s)
        balance = max(abs(a.drift_eV - s[200].drift_eV) for a in (s[i] for i in range(201, 241)))
        if not (len(s) == 241 and not s.remaining and peak < .0001):
            raise ValueError('Unexpected trajectory or residual')
        return [seed, angle, .5/(1 << r), f.pattern, f.hcp, f.fcc, f.work_eV, f.heat_eV, f.temperature_K,
                f.dx_A, f.dy_A, peak, balance, math.dist(tuple(f.position[0]), tuple(s[0].position[0]))]


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('out', type=Path)
    parser.add_argument('--jobs', type=int, choices=range(1, 17), default=3)
    parser.add_argument('--convergence', action='store_true')
    args = parser.parse_args()
    if args.convergence:
        trials = [(args.source, 42, angle, r) for angle in (90, 150) for r in range(3)]
    else:
        trials = [(args.source, seed, a, 0) for seed in range(43, 75) for a in (90, 150)]
    with args.out.open('x') as out, ThreadPoolExecutor(max_workers=args.jobs) as executor:
        writer = csv.writer(out, lineterminator='\n')
        writer.writerow(('seed angle_deg dt_fs sequence hcp fcc work_eV heat_eV final_K '
                         'dx_A dy_A peak_error_eV isolated_error_eV first_shift_A').split())
        rows = list(executor.map(simulate, trials))
        writer.writerows(rows)
        print(Counter((a[1], a[3]) for a in rows))
        print('Largest energy residual', max(a[11] for a in rows), 'eV')


if __name__ == '__main__':
    main()
