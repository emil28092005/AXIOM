"""Finite open-path relaxation followed by unwrapped RPMD. No volume moves."""
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
from tempfile import TemporaryDirectory
from math import dist, fsum
from pathlib import Path
import subprocess
from struct import Struct, unpack_from
from zlib import crc32
from read import Recording, check, vectors
from vacuum96 import PROJECT
from series import NAMES

PROGRAM=PROJECT/'bin/axiom-vacuum-paths'
CASES=[('demo',p,i) for i in range(1,4) for p in (128,64,256)]
CASES+=[(name,128,1) for name in NAMES[1:]]
HEADER=Struct('<8s4IdQ')
PLANE=Struct('<288d')


def label(case):
    name,p,i=case
    return f'{name}-P{p}-{i}'


def settings(case):
    name,p,i=case
    index=NAMES.index(name)
    return 741000+index*100+i,911000+index*100+i


def read_paths(path):
    b=path.read_bytes()
    check(44<=len(b)<=44+256*PLANE.size,'Bad length')
    tag,source,t,p,n,T,seed=HEADER.unpack_from(b)
    check(tag==b'AXVQ0001' and p in (16,32,64,128,256) and 3<=T<=12 and n and seed and
          len(b)==44+p*PLANE.size and crc32(b[:-4])==unpack_from('<I',b,len(b)-4)[0],
          'Damaged free paths')
    rows=[vectors(PLANE.unpack_from(b,40+i*PLANE.size)) for i in range(p)]
    return (source,t,p,n,T,seed),rows


def centres(rows):
    return [tuple(fsum(v)/len(rows) for v in zip(*group)) for group in zip(*rows)]


def radial(r,speed):
    c=tuple(fsum(row)/len(r) for row in zip(*r))
    k=max(range(len(r)),key=lambda i:dist(r[i],c))
    return k+1,tuple((x-y)*speed/dist(r[k],c) for x,y in zip(r[k],c))


def run(program,step,source,destination,*parameters):
    if destination.exists():
        check((destination/('paths.axz' if step=='sample' else 'motion.axy')).is_file(),
              'Incomplete '+str(destination))
        return
    print('Starting',destination,flush=True)
    with TemporaryDirectory(dir=destination.parent,prefix='running-') as name:
        work=Path(name)/'out'
        with (Path(name)/'progress.log').open('w') as stream:
            subprocess.run([program,step,source,work,*map(str,parameters)],stdout=stream,check=True)
        (Path(name)/'progress.log').rename(work/'progress.log')
        work.rename(destination)
    print('Completed',destination,flush=True)


def trial(case,opts):
    name,p,repeat=case
    qseed,vseed=settings(case)
    path=opts.source/(name+'-cool.axu')
    output=opts.output/label(case)
    output.mkdir(exist_ok=True)
    run(opts.program,'sample',path,output/'start',10000,4.2,p,3600,qseed)
    axz=output/'start/paths.axz'
    (crc,t,n,steps,T,seed),rows=read_paths(axz)
    original=Recording(path)
    check((crc,t,n,steps,T,seed)==(crc32(original.blob[:-4]),10000,p,3600,4.2,qseed),
          'Configuration or source mismatch')
    r=centres(rows)
    if p==128 and repeat==1:
        for speed in (0,500,1200):
            k,dv=radial(r,speed)
            run(opts.program,'motion',axz,output/f'k{speed}',5000,2,opts.threads,vseed,k,*dv)
    if name=='demo' and repeat==1:
        for sub in ((1,4) if p==128 else (2,)):
            run(opts.program,'motion',axz,output/f'grid{sub}',1000,sub,opts.threads,vseed)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--program',type=Path,default=PROGRAM)
    parser.add_argument('--jobs',type=int,choices=range(1,9),default=2)
    parser.add_argument('--threads',type=int,choices=range(1,17),default=1)
    parser.add_argument('--only',nargs='+',choices=list(map(label,CASES)))
    args=parser.parse_args()
    args.output.mkdir(exist_ok=True,parents=True)
    args.program=args.program.resolve(strict=True)
    selected=[case for case in CASES if not args.only or label(case) in args.only]
    with ThreadPoolExecutor(args.jobs) as pool:
        tasks=[pool.submit(trial,case,args) for case in selected]
        for task in tasks:
            task.result()
    print('Done',len(selected),'cases')


if __name__=='__main__':
    main()
