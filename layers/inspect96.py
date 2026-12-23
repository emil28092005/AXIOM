"""Read 96-centre AXP snapshots and check AXIOM results independently.

Usage: python3 -B layers/inspect96.py sample/layers/free [--xyz out.xyz]
       python3 -B layers/inspect96.py sample/layers/free/4K.axp
       python3 -B layers/inspect96.py my_heat/last.axt --xyz my_heat.xyz
       python3 -B layers/inspect96.py my_run/isobar.axn --xyz paths.xyz
Only Python 3 and the bundled geometric classifier are used.
"""
from argparse import ArgumentParser
from collections import Counter
import cmath
import csv
from itertools import product
import json
import math
import random
from pathlib import Path
import statistics
import struct
import sys
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'analysis'))
from shells import classify

HEADER = struct.Struct('<8sIIQ4d8Q')
N = 96
STAGES = ['motion', 'search', 'quench', 'quantum', 'hot', '12K', '6K', '4K']
SLICES = [1, 1, 1, 16, 16, 64, 128, 256]
STEPS = [6500, 12000, 600, 1000, 900, 200, 400, 1400]


def check(value, why):
    if not value:
        raise ValueError(why)


def compare(a, b, label):
    check(math.isclose(float(a), float(b), rel_tol=2e-10, abs_tol=2e-10),
          f'{label}   {a} differs from {b}')


def thermal_paths(path):
    header = struct.Struct('<8sII4dQII')
    with path.open('rb') as f:
        data = f.read(header.size + 256*N*24 + 5)
    check(len(data) >= header.size + 4, f'{path} truncated')
    tag, count, p, a, b, c, t, seed, warm, samples = header.unpack_from(data)
    check(tag == b'AXTP0001' and count == N and p in (16,32,64,128,256)
          and len(data) == header.size + p*N*24 + 4, f'{path} header or size')
    check(int.from_bytes(data[-4:], 'little') == zlib.crc32(data[:-4]), f'{path} CRC32')
    check(4 <= t <= 30 and 0 < seed < 2**53 and 0 <= warm <= 100000 and 10 <= samples <= 100000
          and warm % 10 == samples % 10 == 0, f'{path} run parameters')
    check(10 < a < 32 and abs(b-a*math.sqrt(.75)) < 1e-10
          and abs(c-a*math.sqrt(1.5)) < 1e-10, f'{path} box')
    density = N/(a*b*c)
    check(.020-1e-12 <= density <= .028+1e-12, f'{path} concentration')
    raw = list(struct.iter_unpack('<3d', data[header.size:-4]))
    check(all(abs(x) < 100 for r in raw for x in r), f'{path} invalid coordinates')
    paths = [raw[j:j+N] for j in range(0, len(raw), N)]
    info = dict(ensemble='NVT', temperature_K=t, number_density_A3=density,
                density_kg_m3=2015.65006446*density/.602214076, sampling_seed=str(seed),
                warmup_sweeps=warm, production_sweeps=samples)
    return (a,b,c), paths, info


def isobaric_paths(path):
    header = struct.Struct('<8sII2dQ6I3d6Q')
    row = struct.Struct('<5I9d288f')
    with path.open('rb') as f:
        data = f.read(14000001)
    check(header.size+4<=len(data)<=14000000, f'{path} truncated or too large')
    check(int.from_bytes(data[-4:],'little')==zlib.crc32(data[:-4]),f'{path} CRC32')
    tag,count,p,t,pressure,seed,warm,n,start,source,done,frames,*tail=header.unpack_from(data)
    end=header.size+N*24*p
    check(tag==b'AXNP0001' and count==N and p in (16,32,64,128,256)
          and len(data)==end+row.size*frames+4, f'{path} header or size')
    check(4<=t<=20 and 0<=pressure<=5 and 0<seed<2**53 and start in (4,7)
          and 0<=warm<=50000 and 10<=n<=50000 and warm%10==n%10==0
          and done==warm+n and frames==1+done//10, f'{path} incomplete or bad run')
    box=tuple(tail[:3])
    raw=list(struct.iter_unpack('<3d',data[header.size:end]))
    check(all(abs(x)<100 for v in raw for x in v),f'{path} invalid coordinates')
    paths=[raw[i:i+N] for i in range(0,len(raw),N)]
    volume=[]
    last=(0,0)
    for j,d in enumerate(row.iter_unpack(memoryview(data)[end:-4])):
        i,acc,lim,fcc,hcp,x,y,z=d[:8]
        check(i==10*j and acc>=last[0] and lim>=last[1] and acc+lim<=i
              and acc+lim-sum(last)<=10 and fcc+hcp<=N, f'{path} counters')
        check(10<x<32 and abs(y-x*math.sqrt(.75))<1.e-8 and abs(z-x*math.sqrt(1.5))<1.e-8
              and .018-1.e-12<=N/(x*y*z)<=.036+1.e-12, f'{path} box')
        check(all(abs(v)<100. for v in d[14:]) and all(math.isfinite(v) for v in d[8:14]),
              f'{path} non-finite frame')
        last=(acc,lim)
        if i>warm:
            volume.append(x*y*z)
    check((x,y,z)==box and last==tuple(tail[-2:]), f'{path} final cell or counters')
    check(all(abs(a-b)<2.e-6 for a,b in zip(d[14:],(x for r in centroids(paths) for x in r))),
          f'{path} final centroids')
    density=N/math.prod(box)
    mean_v=statistics.fmean(volume)
    mass=2015.65006446/.602214076
    info=dict(ensemble='NPT',temperature_K=t,pressure_MPa=pressure,number_density_A3=density,
              density_kg_m3=mass*N/mean_v,instant_density_kg_m3=mass*density,mean_volume_A3=mean_v,
              sampling_seed=str(seed),source_crc32=source,start='hot' if start==4 else '4K',
              warmup_sweeps=warm,production_sweeps=n)
    return box,paths,info


def load(path):
    if path.suffix.lower() in ('.axt','.axn'):
        box, paths, info = (isobaric_paths if path.suffix.lower()=='.axn' else thermal_paths)(path)
        steps = info['warmup_sweeps'] + info['production_sweeps']
        return box, paths, info['ensemble'], info['temperature_K'], steps
    with path.open('rb') as f:
        data = f.read(125 + 256*N*24)
    check(len(data) >= 124, f'{path} truncated')
    tag, st, p, rng, x, y, z, t, *numbers = HEADER.unpack_from(data)
    check(tag == b'AXPH0001' and 1 <= st <= 7 and p == SLICES[st] and
          len(data) == 124 + p*N*24, f'{path} header or size')
    check(struct.unpack_from('<I', data, len(data)-4)[0] == zlib.crc32(data[:-4]), f'{path} CRC32')
    check(3 <= t <= 120 and all(10 <= d <= 64 for d in (x, y, z)), f'{path} box or temperature')
    steps, moves, kept, bridges, changed, V, accepted, limited = numbers
    check(steps <= STEPS[st] and steps*N == moves and kept <= moves and changed <= bridges <= moves*p
          and accepted+limited <= V and V == (steps if st >= 5 else 0), f'{path} counters')
    raw = list(struct.iter_unpack('<3d', data[HEADER.size:-4]))
    check(all(abs(a) <= 100 for r in raw for a in r), f'{path} invalid coordinates')
    return (x, y, z), [raw[j:j+N] for j in range(0, len(raw), N)], STAGES[st], t, steps


def centroids(planes):
    return [tuple(map(statistics.fmean, zip(*r))) for r in zip(*planes)]


def classifications(L, points):
    a, b, c = L
    out = []
    for i, (x, y, z) in enumerate(points):
        near = []
        for j, (xx, yy, zz) in enumerate(points):
            if i == j:
                continue
            r = (math.remainder(xx-x, a), math.remainder(yy-y, b), math.remainder(zz-z, c))
            near.append((math.hypot(*r), r))
        near.sort()
        limit = near[12][0]
        if limit >= min(L) * .5:
            for d, (xx, yy, zz) in near[:13]:
                if d > limit:
                    continue
                for u, v, w in product((-a, 0., a), (-b, 0., b), (-c, 0., c)):
                    if u or v or w:
                        r = (xx+u, yy+v, zz+w)
                        near.append((math.hypot(*r), r))
            near.sort()
        out.append(classify(near[:13]))
    return out


def neighborhoods(L, points):
    return Counter(classifications(L, points))


def intensity(L, plane, hkl):
    a, b, c = (n / length for n, length in zip(hkl, L))
    total = sum(cmath.exp(1j*math.tau*(x*a+y*b+z*c)) for x, y, z in plane)
    return abs(total/N)**2


def registry(L, points):
    """Resolve the same six layer shifts as the laboratory in three directions."""
    a, b, c = L
    turns = lambda f: cmath.exp(1j*math.tau*f)
    axial = sum(turns(6*z/c) for x,y,z in points)/N
    absent = '------'
    if abs(axial) <= .5:
        return absent
    levels = [[] for _ in range(6)]
    for x,y,z in points:
        r = 6*z/c-cmath.phase(axial)/math.tau
        index = int(math.copysign(math.floor(abs(r)+.5), r)) % 6
        levels[index].append((turns(4*y/b), turns(4*x/a-2*y/b), turns(-4*x/a-2*y/b)))
    if any(len(group) != 16 for group in levels):
        return absent
    spectrum = [[sum(col)/16 for col in zip(*layer)] for layer in levels]
    phase, letters = 0, ''
    for left,right in zip(spectrum, spectrum[1:]+spectrum[:1]):
        d = sum(y*x.conjugate() for x,y in zip(left,right))/3
        shift = cmath.phase(d)/math.tau
        sign = 1 if shift >= 0 else -1
        if sum(abs(v)**2 for v in left)/3 <= .30 or (d*turns(-sign/3)).real <= .25 or abs(shift-sign/3) >= .10:
            return absent
        letters += 'ABC'[phase]
        phase = (phase+sign) % 3
    return letters if phase == 0 else absent


def stack(L, points):
    # Verify a resolved sequence with just the y harmonic. Unlike the UI
    # this check intentionally does not average three directions.
    A, B, C = L
    normal = sum(cmath.exp(6j*math.tau*z/C) for x, y, z in points)/N
    if abs(normal) < .5:
        return None
    groups = [[] for _ in range(6)]
    for x, y, z in points:
        j = round(6*z/C - cmath.phase(normal)/math.tau) % 6
        groups[j].append(cmath.exp(4j*math.tau*y/B))
    if any(len(g) != 16 or abs(sum(g)) < 8 for g in groups):
        return None
    angles = [cmath.phase(sum(g))/math.tau for g in groups]
    return ''.join('ABC'[round(3*(a-angles[0])) % 3] for a in angles)


def measure(path, wave=None):
    L, planes, stage, T, steps = load(path)
    centres = centroids(planes)
    geom = neighborhoods(L, centres)
    slices = [neighborhoods(L, plane) for plane in planes]
    result = dict(stage=stage, step=steps, temperature_K=T, slices=len(planes),
                  box_A=L, sequence=registry(L, centres), sequence_y=stack(L, centres), fcc=geom['fcc'], hcp=geom['hcp'],
                  other=geom['other'], slice_fcc=statistics.fmean(s['fcc'] for s in slices),
                  slice_hcp=statistics.fmean(s['hcp'] for s in slices),
                  rms_path_A=math.sqrt(statistics.fmean(math.dist(c, x)**2 for p in planes
                                                        for c, x in zip(centres, p))))
    if wave is not None:
        result.update(peak_centroids=intensity(L, centres, wave),
                      peak_slices=statistics.fmean(intensity(L, p, wave) for p in planes))
    return result


def xyz(path, dest):
    L, planes, stage, T, steps = load(path)
    a, b, c = L
    cell = f'Lattice="{a} 0 0 0 {b} 0 0 0 {c}"'
    with dest.open('x') as out:
        for index, plane in enumerate([centroids(planes)] + planes):
            role = f'slice_{index}' if index else 'centroids'
            print(N, file=out)
            print(cell, 'Properties=species:S:1:pos:R:3:id:I:1 pbc="T T T"',
                  f'role={role} stage={stage} T={T} step={steps}', file=out)
            for i, p in enumerate(plane):
                print('X', *p, i+1, file=out)
def records(file):
    with file.open(newline='') as fp:
        return list(csv.DictReader(fp))


def initial_files(folder):
    source = [folder/'parents.csv', *sorted((folder/'input').rglob('*')),
              *sorted((folder/'frames').glob('00-*'))]
    return {p.relative_to(folder): p.read_bytes() for p in source if p.is_file()}


def same_start(left, right, source_seed, seed, qseed):
    inputs = initial_files(left)
    check(inputs == initial_files(right), 'the two preparations or compressed positions differ')
    check(sum(1 for path in inputs if path.suffix == '.xyz' and path.parent.name == 'frames') == 14,
          'incomplete compression data')
    keys = [int((left/'input'/str(i)/'origin/source.txt').read_text()) for i in [1, 2, 3]]
    check(keys == random.Random(source_seed).sample(range(1, 2**32), 3), 'wrong origin')
    for field, root in [(0, left), (24, right)]:
        version, s, density, bath, f, ratio, qs, glide = (root/'plan.txt').read_text().split()
        check((version, int(s), float(density), float(bath), float(f), int(ratio), int(qs), int(glide))
              == ('AX-LAYERS-1', seed, .041, 48, field, 4, qseed, 48), 'incorrect plan')


def labels(root):
    parents = records(root/'parents.csv')
    check(len(parents) == N, 'parent table')
    gas, nuclei, electrons, seeds = {}, set(), set(), set()
    radiation = []
    for group in range(3):
        feed = root/'input'/str(group+1)/'origin'/'feed'
        photons = records(feed/'emission.csv')
        check(len(photons) == 64, 'emission table')
        for row in photons:
            p, e = (int(row[k]) for k in ('proton', 'electron'))
            check((p-1)//8 == (e-1)//8 == int(row['cell']) and 1 <= p <= 64,
                  'capture outside cell')
            compare(float(row['photon_eV'])*float(row['nm']), 1239.8419843320026, 'photon wavelength')
            radiation.append(float(row['photon_eV']))
            gas[64*group + p] = 64*group + e
    for i, row in enumerate(parents):
        check((int(row['id']), int(row['cell']), int(row['source'])) == (i+1, 1+i//4, 1+i//32),
              'parent index')
        seeds.add(int(row['seed']))
        for suffix in ('a', 'b'):
            p = int(row['proton_'+suffix])
            e = int(row['electron_'+suffix])
            check(gas.get(p) == e and (p-1)//8 == i//4, 'inconsistent capture label')
            nuclei.add(p)
            electrons.add(e)
    check(nuclei == electrons == set(range(1, 193)) and len(seeds) == 24, 'incomplete ancestry')
    return math.fsum(radiation)


def pressure(root):
    volumes = []
    accepted = 0
    for b in range(14):
        part = (root/'frames'/f'07-{b:04}.vol').read_text().splitlines()
        check(len(part) == 100, 'pressure trace length')
        for row in part:
            t, v, ok, limited = row.split()
            check(int(t) == 1+len(volumes) and limited == '0' and
                  int(ok)-accepted in (0, 1), 'pressure step')
            check(N/.036 <= float(v) <= N/.018, 'volume bounds')
            if volumes and int(ok) == accepted:
                compare(volumes[-1], v, 'unchanged volume')
            accepted = int(ok)
            volumes.append(float(v))
    V = statistics.fmean(volumes[400:])
    var = statistics.pvariance(volumes[400:])
    vm = .602214076*V/N
    density = 2015.65006446/vm
    bulk = 13.80649 * 4.2 * V/var
    return dict(volume_A3=V, variance_A6=var, molar_cm3=vm, density_kg_m3=density,
                bulk_MPa=bulk, compression_m_s=math.sqrt(bulk*1.e6/density))


def verify(root):
    report = json.loads((root/'summary.json').read_text())
    check((report['molecules'], report['slices']) == (96, 256), 'counts')
    compare(report['pressure_MPa'], .101325, 'target pressure')
    compare(report['temperature_K'], 4.2, 'temperature')
    light = labels(root)
    bulk = pressure(root)
    for k, v in bulk.items():
        compare(v, report[k], k)
    row, = records(root/'medium.axv')
    for key, v in (('pressure_target_MPa', .101325), ('temperature_K', 4.2), ('beads', 256),
                   ('measured_sweeps', 1000), ('molar_cm3', bulk['molar_cm3']),
                   ('bulk_modulus_MPa', bulk['bulk_MPa'])):
        compare(v, row[key], 'wave input ' + key)
    states = []
    check([s['stage'] for s in report['states']] == ['quench', 'quantum', 'hot', '4K'], 'stage list')
    for source in report['states']:
        name = source['stage']
        result = measure(root/(name+'.axp'), source['max_wave'])
        check(result['stage'] == name and result['step'] == STEPS[STAGES.index(name)], 'state label')
        for key in ('fcc', 'hcp', 'slice_fcc', 'slice_hcp', 'rms_path_A', 'peak_centroids', 'peak_slices'):
            compare(source[key], result[key], name + ' ' + key)
        if name in ('4K', 'quench') and source['sequence'] != '------' and result['sequence_y']:
            check(result['sequence_y'] == source['sequence'], 'resolved layer shifts')
        states.append(result)
    return dict(photons=192, radiation_eV=light, molar_cm3=bulk['molar_cm3'],
                density_kg_m3=bulk['density_kg_m3'], bulk_MPa=bulk['bulk_MPa'], states=states)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--xyz', type=Path, help='ExtXYZ file with centroids and all slices')
    args = parser.parse_args()
    if args.source.is_dir() and (args.source/'isobar.axn').is_file():
        args.source /= 'isobar.axn'
    if args.source.is_dir() and (args.source/'last.axt').is_file():
        args.source /= 'last.axt'
    folder = args.source.is_dir()
    report = verify(args.source) if folder else measure(args.source)
    print(json.dumps(report, allow_nan=False, indent=2))
    if args.xyz:
        xyz(args.source/'4K.axp' if folder else args.source, args.xyz)


if __name__ == '__main__':
    main()
