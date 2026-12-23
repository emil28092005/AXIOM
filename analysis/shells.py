"""Geometry analysis for AXIOM AXQH0001 files, independent of the simulator.

Pure Python 3.9+. Only the local close-packed signatures of adaptive CNA are
tested, with an extra requirement of exactly 12 neighbours inside the cutoff.
References and interpretation in README.md. No fitted reference coordinates.
"""
import argparse
import csv
from itertools import combinations, product
import math
from pathlib import Path
import statistics
import struct
import sys
import zlib

SIZE = 32
COUNTS = ('fcc', 'hcp', 'other')


def load(path):
    """Read unwrapped paths, retaining molecule-major order. Check geometry only."""
    with path.open('rb') as f:
        data = f.read(605 + 768 * 256)
    if len(data) < 604 or data[:8] != b'AXQH0001':
        raise ValueError(f'{path}: expected an AXQH0001 file')
    if zlib.crc32(data[:-4]) != struct.unpack_from('<I', data, len(data) - 4)[0]:
        raise ValueError(f'{path}: invalid CRC32')
    beads, _, density, temperature = struct.unpack_from('<IIdd', data, 24)
    if beads not in (1, 8, 16, 32, 64, 128, 256) or len(data) != 604 + 768 * beads:
        raise ValueError(f'{path}: inconsistent size or number of slices')
    if not (0.018 <= density <= 0.034 and 3. <= temperature <= 80.):
        raise ValueError(f'{path}: invalid density or temperature')
    box = (SIZE / density) ** (1.0 / 3)
    coords = list(struct.iter_unpack('<3d', data[600:-4]))
    if any(not abs(x) < 10 * box for p in coords for x in p):
        raise ValueError(f'{path}: invalid path coordinate')
    paths = [coords[i:i+beads] for i in range(0, len(coords), beads)]
    return box, temperature, paths


def centroids(paths):
    return [tuple(map(statistics.fmean, zip(*ring))) for ring in paths]


def shell(points, i, box):
    """Nearest copies in a single unwrapped local frame, not a periodic bond graph."""
    x0, y0, z0 = points[i]
    near = []
    for j, (x, y, z) in enumerate(points):
        if i != j:
            v = (math.remainder(x - x0, box), math.remainder(y - y0, box),
                 math.remainder(z - z0, box))
            near.append((math.hypot(*v), v))
    near.sort()
    # Inside a radius of L/2 at most one copy can be present per particle.
    # If the first 13 lie inside, no extra images can affect the decision.
    # Otherwise also enumerate potential competitors up to the 13th radius.
    limit = near[12][0]
    if limit >= box / 2:
        for d, (x, y, z) in near[:]:
            # Lower bound for every non-primary image of this particle.
            if d*d + box * (box - 2*max(abs(x), abs(y), abs(z))) > limit*limit + 1.e-12:
                continue
            for u, v, w in product((-box, 0., box), repeat=3):
                if u or v or w:
                    r = (x + u, y + v, z + w)
                    near.append((math.hypot(*r), r))
        near.sort()
    return near[:13]


def classify(near):
    """Common-neighbour signatures specialised to 421 (disjoint) and 422 (joined)."""
    r1 = statistics.fmean(d for d, _ in near[:12])
    cut = (1 + math.sqrt(2.)) / 2 * r1
    if not (0 < near[0][0] and near[11][0] < cut <= near[12][0]):
        return 'other'
    # The 12 sites surrounding the centre must each share four neighbours
    # with it. For each centre-site bond those four must be joined by two edges.
    adjacent = [set() for _ in range(12)]
    for i, j in combinations(range(12), 2):
        if math.dist(near[i][1], near[j][1]) < cut:
            adjacent[i].add(j)
            adjacent[j].add(i)
    if any(len(group) != 4 for group in adjacent):
        return 'other'
    joined = 0
    for group in adjacent:
        edges = [(u, v) for u, v in combinations(group, 2) if v in adjacent[u]]
        if len(edges) != 2:
            return 'other'
        if len(set(edges[0] + edges[1])) == 3:
            joined += 1
    return {0: 'fcc', 6: 'hcp'}.get(joined, 'other')


def analyze(points, box):
    rings = [shell(points, i, box) for i in range(len(points))]
    labels = [classify(r) for r in rings]
    return (tuple(labels.count(key) for key in COUNTS), statistics.fmean(
        d for r in rings for d, _ in r[:12]), statistics.fmean(
        r[12][0] - r[11][0] for r in rings), labels)


def measure(path):
    box, temperature, paths = load(path)
    centres = centroids(paths)
    counts, distance, gap, labels = analyze(centres, box)
    p = len(paths[0])
    slices = [analyze(row, box)[0] for row in zip(*paths)]
    return dict(temperature_K=temperature, slices=p, box_A=box,
                fcc=counts[0], hcp=counts[1], other=counts[2],
                mean_12_A=distance, gap_13_12_A=gap,
                slice_fcc=statistics.fmean(s[0] for s in slices),
                slice_hcp=statistics.fmean(s[1] for s in slices),
                sites=''.join(a[0].upper() if a != 'other' else '.' for a in labels))
def experiment(root):
    # The hot and cold states are different branches from the same 21 K point.
    initial = next((p for p in (root/'origin'/'joined.axq', root/'origin'/'random.axq',
                                root/'input.axq') if p.is_file()), None)
    if initial is not None:
        yield 'input', initial
    for name in ('crystal', 'expanded', 'heated'):
        path = root/'material'/(name + '.axq')
        if name != 'expanded' or path.exists():
            yield name, path


def sources(path, series):
    if series:
        for name in ('connected', 'feedback'):
            for state, f in experiment(path/name):
                yield name, '-', state, f
        for group in ('paired', 'batch'):
            with (path/group/'plan.csv').open() as fp:
                plan = list(csv.DictReader(fp))
            if len(plan) != 12 or len({p['seed'] for p in plan}) != 12:
                raise ValueError(f'{group}: expected 12 distinct AXIOM trials')
            for info in plan:
                seed = str(int(info['seed']))
                for state, f in experiment(path/group/seed):
                    yield group, seed, state, f
    elif path.is_dir():
        for state, f in experiment(path):
            yield path.name, '-', state, f
    else:
        yield path.name, '-', 'snapshot', path


def rows(path, series):
    for group, seed, state, file in sources(path, series):
        values = measure(file)
        out = dict(group=group, seed=seed, state=state)
        out.update((k, f'{v:.8f}' if type(v) is float else str(v)) for k, v in values.items())
        yield out


def verify(records, path):
    with path.open(newline='') as fp:
        expected = list(csv.DictReader(fp))
    if len(expected) != len(records):
        raise ValueError('Different row counts')
    for n, (row, ref) in enumerate(zip(records, expected), start=2):
        if row.keys() != ref.keys():
            raise ValueError(f'{path} row {n}: unexpected columns')
        for key in row:
            if key not in ref or row[key] != ref[key] and (
                key not in {'box_A', 'mean_12_A', 'gap_13_12_A'}
                or not math.isclose(float(row[key]), float(ref[key]), abs_tol=2e-8)
            ):
                raise ValueError(f'{path} row {n}, column {key} differs')
    print(f'{len(records)} snapshots agree with {path}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='AXQ, experiment folder or sample root with --series')
    parser.add_argument('--series', action='store_true', help='Analyze both trial series and demo runs')
    target = parser.add_mutually_exclusive_group()
    target.add_argument('--out', type=Path, help='Create new CSV instead of stdout')
    target.add_argument('--check', type=Path, help='Compare all fields with supplied CSV')
    args = parser.parse_args()
    try:
        table = list(rows(args.source, args.series))
        if args.check:
            verify(table, args.check)
            return
        fp = args.out.open('x', newline='') if args.out else sys.stdout
        try:
            writer = csv.DictWriter(fp, fieldnames=list(table[0]), lineterminator='\n')
            writer.writeheader()
            writer.writerows(table)
        finally:
            if args.out:
                fp.close()
    except (OSError, ValueError, KeyError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
