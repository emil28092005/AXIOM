"""Cross-check ten families of diffraction peaks with the Rattle worker.

The input may be one AXQ, a full --create folder, or the material folder.
Use --out to retain a CSV and --verify to require a strong {111} signal and
a brighter mean over {111},{200},{220} than over {100},{110},{210}.
This is an equal-time intensity of point centres, averaged over imaginary
time and symmetry-equivalent orientations in a particular cubic frame.
"""
import argparse
import csv
from itertools import permutations, product
import math
import os
from pathlib import Path
import statistics
import struct
import subprocess
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from axiom import Cryo

FAMILIES=('100','110','111','200','210','211','220','310','311','222')
FIELDS=['sample','hkl','same_parity','directions','q_inv_A','rattle_I','engine_I','min_I','max_I','max_abs_error']


def directions(family):
    # Two conventional cells per box edge. Omit -q because |F(-q)|=|F(q)|.
    stars=set()
    for p in permutations(map(int,family)):
        for signs in product([-1,1],repeat=3):
            vec=tuple(2*h*s for h,s in zip(p,signs))
            if next(component for component in vec if component)>0:
                stars.add(vec)
    return sorted(stars)


def worker():
    binary=os.environ.get('AXIOM_PEAKS')
    if binary:
        return Path(binary).resolve(strict=True)
    source=Path(__file__).resolve()
    for parent in (source.parents[1],source.parents[2]):
        file=parent/'bin'/'peaks-rt'
        if file.is_file():
            return file
    return None


def analyze(path,binary,label=None):
    families=[directions(name) for name in FAMILIES]
    qlist=sum(families,[])
    with Cryo.load(path) as q:
        s=q.sample
        reference=q.scatter(qlist)
        paths=q.paths()
    # Full precision AXQ points. No GPU display offsets or decimation.
    sites=[tuple(v-s.box*round(v/s.box) for ring in paths
                 for v in (ring[b].x,ring[b].y,ring[b].z)) for b in range(s.beads)]
    packed=struct.Struct('<100d')
    payload=b''.join(packed.pack(s.box,*wave,*slice_) for wave in qlist for slice_ in sites)
    raw=subprocess.run([str(binary)],input=payload,stdout=subprocess.PIPE,timeout=120,check=True)
    values=struct.unpack(f'<{len(sites)*len(qlist)}d',raw.stdout)
    if not all(math.isfinite(v) and 0<=v<=1.00000000001 for v in values):
        raise ValueError('Non-physical intensity')
    block=s.beads
    measured=[statistics.mean(values[i:i+block]) for i in range(0,len(values),block)]
    rows=[]
    offset=0
    for family,star in zip(FAMILIES,families):
        end=offset+len(star)
        ref,obs=reference[offset:end],measured[offset:end]
        diff=max(abs(a-b) for a,b in zip(ref,obs))
        allowed=len(set(int(i)%2 for i in family))==1
        magnitude=math.hypot(*star[0])*2*math.pi/s.box
        rows.append([label or path.stem,family,int(allowed),2*len(star),magnitude,statistics.mean(obs),
                     statistics.mean(ref),min(obs),max(obs),diff])
        if diff>1.e-10 or family=='111' and abs(s.bragg-rows[-1][5])>1.e-10:
            raise ValueError(f'Worker and engine disagree for {family} in {path}')
        offset=end
    return rows


def contrast(rows):
    by_index={r[1]:r[5] for r in rows}
    return (statistics.mean(by_index[k] for k in ('111','200','220')),
            statistics.mean(by_index[k] for k in ('100','110','210')))


def measure(paths,binary,out=None,verbose=False):
    batches=[]
    for path in paths:
        rows=analyze(path,binary)
        bright,dark=contrast(rows)
        if verbose:
            print(f'{path}   Allowed {bright:.6f}    mixed {dark:.6f}')
            for row in rows:
                print(f'  {row[1]}   |q|={row[4]:.3f} A^-1   I={row[5]:.6f}   '
                      f'spread {row[7]:.5f} .. {row[8]:.5f}')
        batches.append(rows)
    if out:
        with out.open('x',newline='') as fp:
            log=csv.writer(fp,lineterminator='\n')
            log.writerow(FIELDS)
            for batch in batches:
                log.writerows(batch)
    return batches


def catalog(folder):
    """Measure diffraction on the native worker once per published run."""
    output=folder/'peaks.csv'
    if output.is_file():
        return
    binary=worker()
    cpu=Path('/proc/cpuinfo')
    if binary is None or (cpu.exists() and 'avx2' not in cpu.read_text().split()):
        return
    samples=[folder/(name+'.axq') for name in ('crystal','expanded','heated')]
    print('Rattle: measuring 10 reflection families',flush=True)
    import tempfile
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        path=Path(temp)/'peaks.csv'
        groups=measure([p for p in samples if p.exists()],binary,path)
        path.replace(output)
    print(f'Maximum intensity difference: {max(r[-1] for batch in groups for r in batch):.3g}',flush=True)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('--out',type=Path)
    parser.add_argument('--verify',action='store_true')
    args=parser.parse_args()
    binary=worker()
    if not binary:
        parser.error('Build the Rattle worker with matter/build-peaks.sh or set AXIOM_PEAKS')
    if args.out and args.out.exists():
        parser.error('Use a new file for --out')
    src=args.source
    if src.is_dir():
        if (src/'material').is_dir():
            src=src/'material'
        paths=[src/(name+'.axq') for name in ('crystal','expanded','heated') if (src/(name+'.axq')).is_file()]
    else:
        paths=[src]
    if not paths:
        parser.error('No samples in this folder')
    passed=True
    groups=measure(paths,binary,args.out,True)
    for path,rows in zip(paths,groups):
        signal,background=contrast(rows)
        ordered=rows[2][5]>.35 and signal>background
        passed &= (not ordered) if path.stem=='heated' else ordered
    print('Maximum disagreement:',max(row[-1] for group in groups for row in group))
    if args.verify and not passed:
        sys.exit(2)


if __name__=='__main__':
    main()
