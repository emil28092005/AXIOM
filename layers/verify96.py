"""Check recorded 96-molecule runs, including unfavourable outcomes.

By default verify the four playable runs and all volume statistics.
Pass --all to reclassify the exploratory trials and every additional
path slice of the 10 repeats from their coordinates.
"""
import argparse
from collections import Counter, defaultdict
import gzip
import json
import math
from pathlib import Path
import statistics
import tempfile
import sys

from inspect96 import (N, STAGES, centroids, check, compare, load, measure, neighborhoods,
                       records, verify, xyz)

BASE = Path(__file__).resolve().parents[1]
ROOT = BASE / ('sample' if (BASE / 'sample').is_dir() else 'samples') / 'layers'


def frames(root, *, check_echo=True):
    stages = [('motion', 131), ('search', 121), ('quench', 30), ('quantum', 101), ('hot', 91),
              ('12K', 20), ('6K', 40), ('4K', 140)]
    all_rows = records(root/'history.csv')
    check(Counter(a['stage'] for a in all_rows) == dict(stages), 'frame counts')
    check(''.join(f.read_text() for f in sorted((root/'frames').glob('*.csv'))) ==
          (root/'history.csv').read_text().split('\n', 1)[1], 'history does not match blocks')
    end = {}
    i = 0
    for name in sorted((root/'frames').glob('*.xyz')):
        with name.open() as fp:
            while line := fp.readline():
                check(int(line) == N, 'frame size')
                row = all_rows[i]
                comment = fp.readline()
                check(f"step={row['index']} stage={row['stage']} " in comment, 'frame step')
                points = []
                for j in range(N):
                    item = fp.readline().split()
                    check(item[0] == 'X' and int(item[-1]) == j+1 and len(item) == 8, 'frame labels')
                    points.append(tuple(map(float, item[1:7])))
                check(all(abs(x) < 100. for p in points for x in p), 'frame position')
                end[row['stage']] = points
                i += 1
    check(i == len(all_rows), 'missing coordinates')
    for stage in STAGES[1:]:
        L, planes, actual, T, steps = load(root/(stage+'.axp'))
        check(actual == stage, 'wrong stage')
        for c, b, point in zip(centroids(planes), planes[0], end[stage]):
            check(math.dist(c+b, point) < 1e-8, 'final frame does not match snapshot')
    check((root/'4K.axp').read_bytes() == (root/'pressure.axp').read_bytes(), 'wrong pressure checkpoint')
    if not check_echo:
        return None
    echo = records(root/'echo/locations.csv')
    check(len(echo) == 9, 'echo grid')
    errors = [float(a['error_mm']) for a in echo]
    for row in echo:
        compare(.1*math.hypot(float(row['target_x'])-float(row['estimated_x']),
                              float(row['target_y'])-float(row['estimated_y'])), row['error_mm'], 'echo location')
    check(max(errors) < .2, 'echo error')
    return max(errors)


def kind(s):
    if s == '------':
        return 'unresolved'
    check(len(s) == 6 and all(c in 'ABC' and c != s[i-1] for i, c in enumerate(s)), 'invalid sequence')
    p = sum(s[i-1] == s[(i+1) % 6] for i in range(6))
    return 'hcp' if p == 6 else 'fcc' if p == 0 else 'mixed'


def pilots(root, full):
    index = records(root/'pilots.csv')
    check(len(index) == len(set(tuple(row[s] for s in ('source', 'seed', 'bath_K', 'field_K'))
                                  for row in index)) == 464, 'pilot count')
    free = Counter(kind(row['after']) for row in index if float(row['field_K']) == 0)
    field = Counter(kind(row['after']) for row in index if float(row['field_K']) != 0)
    check(free == dict(unresolved=418, fcc=5, mixed=5), 'unbiased pilot count')
    check(field == dict(unresolved=7, fcc=2, mixed=21, hcp=6), 'field pilot count')
    with gzip.open(root/'pilots.xyz.gz', 'rt') as fp:
        for i, request in enumerate(index):
            check(int(request['trial']) == i+1 and int(fp.readline()) == N, 'coordinates for pilot')
            label = fp.readline()
            check(f'trial={i+1} T=9' in label, 'pilot header')
            L = [float(label.split('"')[1].split()[j]) for j in [0, 4, 8]]
            compare(N/math.prod(L), request['density_A3'], 'concentration')
            sites = [tuple(map(float, fp.readline().split()[1:4])) for _ in range(N)]
            if full or i % 23 == 0 or kind(request['after']) != 'unresolved':
                classes = neighborhoods(L, sites)
                for key in ('fcc', 'hcp'):
                    check(classes[key] == int(request[key]), f'pilot {i+1} {key}')
        check(not fp.read(1), 'too many pilots')
    rates = records(root/'rates.csv')
    check(len(rates) == 8 and [r['glides_per_sweep'] for r in rates if kind(r['sequence']) == 'hcp'] == ['48'],
          'glide calibration')
    paired = records(root/'paired.csv')
    check(len(paired) == 128, 'paired trials')
    for n in ('0', '48'):
        group = [r for r in paired if r['glide'] == n]
        check([int(a['seed']) for a in group] == list(range(950001, 950065)), 'paired seed range')
        check(all(int(a['attempts']) == 600*int(n) for a in group), 'slab proposals')
        if n == '0':
            check(all(a['sequence'] == 'ACABAB' for a in group), 'no-glide baseline')
        else:
            check(Counter(kind(a['sequence']) for a in group) == {'hcp':5, 'mixed':59}, 'slab classification')
    print('464 preliminary trials, 8 rates and 64 paired repeats OK')


def comparison(root, full):
    samples = records(root/'repeat.csv')
    vols = defaultdict(list)
    for row in records(root/'volumes.csv'):
        series = vols[row['sample'], row['qseed']]
        check(int(row['sweep']) == len(series)+1 and row['limited'] == '0', 'volume series')
        series.append(float(row['volume_A3']))
    check(len(samples) == len(vols) == 12, 'number of independent streams')
    identities = set()
    for r in samples:
        key = (r['sample'], r['qseed'])
        identity = root.parent/r['sample'] if r['qseed'] == '1024182' else root/'-'.join(key)
        info = json.loads((identity/'summary.json').read_text())
        cold = info['states'][-1]
        check(cold['sequence'] == r['sequence'] == 'ABABAB', 'stacking changed')
        paths = identity/'4K.axp'
        L, data, stage, T, steps = load(paths)
        check(stage == '4K' and T == 4.2 and steps == 1400, 'isobaric snapshot')
        check((identity/'plan.txt').read_text().split()[6] == r['qseed'], 'wrong stream')
        identities.add(paths.read_bytes()[-4:])
        v = vols[key][400:]
        check(len(v) == 1000, 'measurement window')
        compare(v[-1], math.prod(L), 'final volume')
        mean = statistics.fmean(v)
        compare(mean*.602214076/N, r['molar_cm3'], 'molar volume')
        compare(13.80649*4.2*mean/statistics.pvariance(v), r['bulk_MPa'], 'volume fluctuations')
        for k in ('molar_cm3', 'density_kg_m3', 'bulk_MPa', 'compression_m_s'):
            compare(r[k], info[k], k)
        geometry = neighborhoods(L, centroids(data))
        for k in ('fcc', 'hcp'):
            compare(r[k], geometry[k], 'repeat ' + k)
        if full and r['qseed'] != '1024182':
            stats = measure(paths, cold['max_wave'])
            for k in ('slice_fcc', 'slice_hcp', 'peak_centroids', 'peak_slices'):
                compare(r[k], stats[k], 'repeat ' + k)
    check(len(identities) == 12, 'duplicate runs')
    for name in ('free', 'hex'):
        values = [float(x['molar_cm3']) for x in samples if x['sample'] == name]
        check(len(values) == 6, 'volume groups')
        se = statistics.stdev(values) / math.sqrt(len(values))
        print(f'{name}   mean volume {statistics.fmean(values):.6f}   SE {se:.6f} cm^3/mol')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--all', action='store_true')
    args = parser.parse_args()
    for n in ('free', 'hex', 'cube', 'mix'):
        folder = ROOT/n
        result = verify(folder)
        err = frames(folder)
        print(f"{n}   {result['states'][-1]['hcp']} HCP    {result['states'][-1]['fcc']} FCC    "
              f"{result['density_kg_m3']:.2f} kg/m^3    maximum range error {err:.5f} mm", flush=True)
    check((ROOT/'free/search.axp').read_bytes() == (ROOT/'mix/search.axp').read_bytes(), 'common search')
    slips = records(ROOT/'free/glides.csv')
    check(len(slips) == 31 and sum(math.hypot(float(s['dx_A']), float(s['dy_A'])) > 1 for s in slips) == 5,
          'glide journal')
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)/'paths.xyz'
        xyz(ROOT/'free/4K.axp', path)
        with path.open() as fp:
            check(sum(1 for _ in fp) == 257*98, 'export frames')
    pilots(ROOT/'study', args.all)
    comparison(ROOT/'study', args.all)


if __name__ == '__main__':
    main()
