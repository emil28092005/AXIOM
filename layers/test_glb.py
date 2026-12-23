"""Cross-check scene coordinates, particle lineage and recorded time, without a renderer."""
from argparse import ArgumentParser
import csv
from itertools import chain
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile

import glb96
from inspect96 import check, centroids, load
from verify96 import ROOT


def decode(file):
    raw = file.read_bytes()
    check(struct.unpack_from('<4sII', raw) == (b'glTF', 2, len(raw)), 'GLB header')
    n, tag = struct.unpack_from('<I4s', raw, 12)
    check(tag == b'JSON' and n % 4 == 0, 'JSON padding')
    doc = json.loads(raw[20:20+n])
    check(struct.unpack_from('<I4s', raw, n+20) == (len(raw)-28-n, b'BIN\0'), 'binary header')
    def data(index):
        a = doc['accessors'][index]
        view = doc['bufferViews'][a['bufferView']]
        if view.get('target') == 34962:
            check(view.get('byteStride') == 12, 'vertex layout')
        j = view.get('byteOffset', 0) + a.get('byteOffset', 0)
        check(j % 4 == 0, 'alignment')
        block = raw[n+28+j:n+28+j+view['byteLength']]
        fmt = {5123:'<H', 5126:'<3f' if a['type']=='VEC3' else '<f'}[a['componentType']]
        values = list(struct.iter_unpack(fmt, block))
        check(len(values) == a['count'], 'accessor length')
        return values

    nodes = doc['nodes'][1:]
    check(len(nodes) in (8,96) and len({n['name'] for n in nodes})==len(nodes), 'unique nodes')
    meta = doc['nodes'][0]['extras']['axiom']
    tags = [n['extras']['axiom'] for n in nodes]
    if 'animations' in doc:
        animation, = doc['animations']
        track = animation['samplers']
        times = [t[0]*meta['fs_per_second'] for t in data(track[0]['input'])]
        coords = []
        for i, channel in enumerate(animation['channels']):
            check(channel['target']==dict(node=i+1, path='translation') and
                  channel['sampler']==i and track[i]['interpolation']=='LINEAR', 'channel mapping')
            coords.append(data(track[i]['output']))
        check(all(len(x)==len(times) for x in coords), 'track length')
    else:
        times, coords = [0], [[n['translation']] for n in nodes]
    check(meta['frames'] == len(times) and meta['particles'] == len(coords), 'pose count')
    positions = [[(x*10,-z*10,y*10) for x,y,z in frame] for frame in zip(*coords)]
    return positions, times, tags


def test(out):
    def make(name, source, *opt):
        f = out/(name+'.glb')
        args = glb96.arguments([str(ROOT/source), str(f), *opt])
        glb96.export(args)
        result = decode(f)
        try:
            glb96.export(args)
        except ValueError:
            return result
        raise AssertionError('Overwrote a scene without --replace')

    low = ROOT/'free'
    L, planes, *_ = load(low/'4K.axp')
    worst = 0.
    count = 0
    def verify(expected, got, box=None):
        nonlocal worst, count
        check(len(got)==len(expected), 'object count')
        for p,q in zip(expected, got):
            residual = [x-y for x,y in zip(p,q)]
            if box:
                residual = [math.remainder(x,d) for x,d in zip(residual,box)]
            d = math.hypot(*residual)
            check(d<2e-6, 'position error')
            worst = max(worst,d)
            count += 1

    for suffix, sample, view in [('centres',0,centroids(planes)), ('slice',256,planes[-1])]:
        xyz, _, ids = make(suffix,'free','--slice',str(sample))
        verify(view,xyz[0],L)
        for key in ('protons','electrons'):
            check(sorted(chain.from_iterable(t[key] for t in ids)) == list(range(1,193)), key)
    check(sum(n['environment']=='hcp' for n in decode(out/'centres.glb')[2])==93,'CNA colours')
    xyz, times, ids = make('camera','free','--mode','atoms')
    with (ROOT/'study'/'cell-1'/'atoms.xyz').open() as f:
        for i in range(len(xyz)):
            check(f.readline().strip()=='8', 'atom count')
            check(abs(times[i]-float(f.readline().split('time_fs=')[1]))<.0002, 'atom time')
            row = []
            for t in ids:
                v = f.readline().split()
                check(tuple(map(int,v[-3:]))==(t['proton'],t['electron'],t['molecule']), 'atom ID')
                row.append(tuple(map(float,v[1:4])))
            verify(row, xyz[i])
        check(not f.read(),'missing atoms')
    xyz, times, _ = make('compression','free','--mode','compression')
    check(len(xyz)==131,'compression length')
    i = 0
    with (low/'history.csv').open() as f:
        records = list(csv.DictReader(f))
    for file in sorted((low/'frames').glob('00-*.xyz')):
        with file.open() as f:
            while f.readline():
                check(abs(times[i]-int(records[i]['index']))<.0003,'compression time')
                box = [float(records[i][k+'_A']) for k in 'xyz']
                f.readline()
                verify([tuple(map(float,f.readline().split()[1:4])) for _ in range(96)],xyz[i],box)
                i += 1
    check(i==131,'compressed source')
    for angle in ('90','150'):
        root = ROOT/('shift-'+angle)
        xyz, times, ids = make('shift-'+angle,root.name,'--mode','pulse')
        box, *_ = load(root/'quench.axp')
        payload = (root/'drive.axd').read_bytes()
        check(len(xyz)==241 and sum(t['layer']==2 for t in ids)==16,'shift record')
        for i, pose in enumerate(xyz):
            j = 40+4736*i
            check(abs(times[i]-struct.unpack_from('<I',payload,j)[0])<.0002,'shift time')
            verify([struct.unpack_from('<3d',payload,j+128+24*k) for k in range(96)], pose, box)
    other = make('saved','mix','--mode','pulse','--track',str(ROOT/'shift-90'/'drive.axd'))
    check(other==decode(out/'shift-90.glb'),'manual checkpoint')
    for extra in [['--slice','257'], ['--rate','nan','--mode','pulse'], ['--mode','pulse'],
                  ['--mode','compression','--stage','hot']]:
        try:
            glb96.export(glb96.arguments([str(low), str(out/'wrong.glb'), *extra]))
        except ValueError:
            continue
        raise AssertionError(f'Incorrectly accepted {extra}')
    print(f'{count} positions verified, maximum coordinate error {worst:.3g} A', flush=True)


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('--godot', type=Path, help='Also verify every pose via Godot')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as name:
        target = Path(name)
        test(target)
        if args.godot:
            project = Path(__file__).resolve().parents[1]/'ports'/'gallery'
            subprocess.run([args.godot, '--headless', '--path', project,
                            '--script', 'res://check.gd', '--', *sorted(target.glob('*.glb'))],
                           check=True, timeout=100)
