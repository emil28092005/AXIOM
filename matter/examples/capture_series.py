"""Paired trajectories from identical H8 clouds with and without a heat bath.

The interval [620, 830] fs is always isolated. Stability is tested every fs.
Data for every draw, including incomplete pairing, are written in seed order.
"""
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
import csv
from pathlib import Path
import statistics
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from axiom import Plasma


def bond_ids(w):
    return frozenset((p.first, p.second) for p in w.pairs())


def trial(seed):
    gas = Plasma()
    while gas.state.atoms < gas.state.total:
        gas.event()
    result = []
    with gas.confine(seed=seed) as w:
        cloud = w.checkpoint()
        for tau in (7, 0):
            w.restore(cloud)
            initial = w.stats
            w.bath(300, tau)
            w.step(15500)
            pairs = bond_ids(w)
            ref = w.stats
            w.bath(300, 0)
            persistent = pairs
            drift = 0.0
            for _ in range(210):
                w.step(25)
                persistent = persistent.intersection(bond_ids(w))
                drift = max(drift, abs(w.stats.balance - ref.balance))
            end = w.stats
            result.append((seed, tau, initial.domains, len(pairs), end.domains, len(persistent),
                           ref.heat, ref.temperature, end.temperature, drift, end.balance - initial.balance))
    return result


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('csv', type=Path)
    parser.add_argument('--seeds', type=int, default=64)
    parser.add_argument('--jobs', type=int, default=1)
    args = parser.parse_args()
    if args.seeds < 1:
        parser.error('Choose at least one cloud')
    columns = ('seed', 'tau_fs', 'initial_pairs', 'pairs_620fs', 'pairs_830fs', 'persistent_pairs',
               'heat_eV', 'T_620_K', 'T_830_K', 'max_drift_isolated_eV', 'final_balance_error_eV')
    rows = []
    args.csv.parent.mkdir(exist_ok=True, parents=True)
    with ThreadPoolExecutor(max_workers=args.jobs) as executor, args.csv.open('w', newline='') as fp:
        out = csv.writer(fp, lineterminator='\n')
        out.writerow(columns)
        for data in executor.map(trial, range(1, args.seeds+1)):
            rows.extend(data)
            out.writerows(data)
            fp.flush()
    for tau in (7, 0):
        group = [r for r in rows if r[1] == tau]
        print(f'tau={tau} fs   pre-bound at start: {sum(r[2] > 0 for r in group)}   '
              f'four persistent pairs: {sum(r[5] == 4 for r in group)}/{len(group)}   '
              f'mean persistent pairs: {statistics.mean(r[5] for r in group):.3f}   '
              f'mean heat: {statistics.mean(r[6] for r in group):.3f} eV   '
              f'max isolated drift: {max(r[9] for r in group):.5f} eV')


if __name__ == '__main__':
    main()
