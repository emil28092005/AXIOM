"""An example game loop from quantum sample to motion and back.

Replays the controls from --motion-demo. The kick is given in model
coordinates, independent of the screen and camera. Runs without Qt.
"""
import argparse
import csv
import math
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from axiom import Cryo, Motion

DELTA=(.014359875582158566,.0069082677364349365,.004559583030641079)


def drive(path,dest,reference=None):
    dest.mkdir(parents=True)
    with Cryo.load(path) as sample, Motion.launch(sample,sample.config.temperature,sample.config.seed) as m, \
            (dest/'trajectory.csv').open('w',newline='') as fp:
        log=csv.writer(fp,lineterminator='\n')
        log.writerow(['action','time_fs','box_A','temperature_K','q6','kinetic_eV','potential_eV','work_eV',
                      'heat_eV','balance_eV','proton_a','proton_b'])
        initial=m.frame
        peak=0.
        def observe(action):
            nonlocal peak
            s=m.frame
            log.writerow([action,s.time,s.box,s.temperature,s.q6,s.kinetic,s.potential,s.work,s.heat,
                          s.balance,s.proton[48],s.proton[49]])
            peak=max(peak,abs(s.balance-initial.balance))
            return s
        def snapshot(name):
            out=dest/(name+'.axk')
            m.save(out)
            if reference and out.read_bytes()!=(reference/'drive'/out.name).read_bytes():
                raise ValueError(f'Controls diverged at {name}')
        def steps(count,bath,L=None):
            for _ in range(count):
                x=m.frame.box
                if L is not None and abs(L-x)>1e-10:
                    m.resize(x+max(-.0125,min(.0125,L-x)))
                m.step(24,.25,bath,60 if bath else 0)
                observe('isolated' if not bath else 'bath')
        observe('initial')
        snapshot('initial')
        steps(24,0)
        m.kick(25,DELTA)
        observe('kick')
        snapshot('kick')
        steps(301,180,14.)
        snapshot('exercise')
        hot=m.frame
        steps(1,180,14.)
        steps(340,21,(32/.0315)**(1/3))
        steps(20,0)
        snapshot('repacked')
        last=m.frame
        with m.project(16,60,sample.config.seed) as state:
            state.save(dest/'input.axq')
            for pos,ring in zip(last.position,state.paths()):
                if any(tuple(pos)!=tuple(v) for v in ring):
                    raise ValueError('Coordinates changed')
            if reference and state.checkpoint()!=(reference/'input.axq').read_bytes():
                raise ValueError('Projection differs from interactive result')
        print(f'Q6 {initial.q6:.5f} -> {hot.q6:.5f} -> {last.q6:.5f}. Max energy residual {peak:.6g} eV.')
        print(f'After {last.time:.0f} fs: {dest/"input.axq"}')
        if reference:
            print('Four AXK states and the AXQ match the interactive experiment.')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('out',type=Path)
    parser.add_argument('--compare',type=Path,help='Path to the saved recast folder')
    args=parser.parse_args()
    if args.out.exists():
        parser.error('Choose an unused directory')
    drive(args.source,args.out,args.compare)


if __name__=='__main__':
    main()
