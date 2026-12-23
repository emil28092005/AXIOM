"""Collect complete recordings of all four branches from each independent source."""
from concurrent.futures import ThreadPoolExecutor
from argparse import ArgumentParser
from pathlib import Path
from vacuum96 import DEMO, PROJECT, World, Plan

STARTS=PROJECT/'ports/gallery/native/starts'
BRANCHES=('gas','cool','slow','fast')
NAMES=('demo',*map(str,range(5001,5013)))


def ensure(condition,message):
    if not condition:
        raise ValueError(message)


def readout(file):
    with World(file) as s:
        x=s.frame()
        ensure(x.time_fs==30000,'Unexpected duration')
        print(file.stem,x.largest,round(x.energy/96,4),round(x.radius_A,4),flush=True)


def trial(root,source,name):
    folder=source/(name+'-24') if name!='demo' else DEMO
    files=[root/(name+'-'+tag+'.axu') for tag in BRANCHES]
    if not files[0].exists():
        with World(folder,Plan(release=0)) as gas:
            gas.advance(30000)
            gas.save(files[0])
            readout(files[0])
    if all(f.is_file() for f in files):
        return
    with World(folder,Plan()) as s:
        s.advance(10000)
        frame=s.frame()
        for hit,file in zip((0,500,1200),files[1:]):
            if file.exists():
                continue
            s.trim(10000)
            ensure(bytes(s.frame())==bytes(frame),'Lost contact with control')
            if hit:
                s.kick(frame.outer,frame.radial(frame.outer,hit))
            s.advance(20000)
            s.save(file)
            readout(file)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.add_argument('--starts',type=Path,default=STARTS)
    parser.add_argument('--jobs',type=int,choices=range(1,9),default=2)
    parser.add_argument('--only',choices=NAMES,nargs='+')
    opts=parser.parse_args()
    opts.output.mkdir(exist_ok=True,parents=True)
    names=list(dict.fromkeys(opts.only or NAMES))
    with ThreadPoolExecutor(opts.jobs) as executor:
        tasks=[executor.submit(trial,opts.output,opts.starts,k) for k in names]
        for task in tasks:
            task.result()
    print('Completed',len(names),'sources')


if __name__=='__main__':
    main()
