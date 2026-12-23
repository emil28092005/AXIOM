"""Change one preparation parameter at a time after the primary vacuum study."""
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import csv
from series import STARTS, NAMES, DEMO
from vacuum96 import Plan, World,N
from read import check

TESTS={'base':{},'width30':dict(sigma=.30),'width35':dict(sigma=.35),
       'width45':dict(sigma=.45),'width48':dict(sigma=.48),
       'dt1':dict(substeps=1),'dt4':dict(substeps=4),
       'time5':dict(release=5000),'time15':dict(release=15000),
       'tau40':dict(first_tau=40.),'tau80':dict(first_tau=80.)}


def trial(out,name,tag,starts):
    plan=Plan(**TESTS[tag])
    t=plan.release_fs
    file=out/f'{name}-{tag}.axu'
    if not file.exists():
        folder=DEMO if name=='demo' else starts/(name+'-24')
        with World(folder,plan) as q:
            q.advance(t+20000)
            q.save(file)
    with World(file) as s:
        check(bytes(s.info.plan)==bytes(plan) and s.info.elapsed_fs==t+20000 and
              s.info.hits==0,'Incompatible recording')
        initial=s.frame(t)
        x=s.frame()
        history=list(s.frames())
        free=history[t//20:]
        largest=min(f.largest for f in free)
        peak=max(f.energy/N for f in free)
        print(name,tag,'min',largest,'final',x.largest,'max E',round(peak,4),flush=True)
        return dict(source=name,tag=tag,width_A=plan.sigma_A,first_tau_fs=plan.first_tau_fs,
                    release_fs=t,substeps=plan.substeps,E_start_K=initial.energy/N,
                    E_end_K=x.energy/N,R_start_A=initial.radius_A,R_end_A=x.radius_A,
                    min_largest=largest,end_largest=x.largest,intact=int(largest==N and peak<0),
                    balance_K=max(abs(f.residual_K/N) for f in history),
                    free_drift_K=max(abs(f.energy-initial.energy)/N for f in free))


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('out',type=Path)
    parser.add_argument('--starts',type=Path,default=STARTS)
    parser.add_argument('--jobs',type=int,choices=range(1,9),default=2)
    a=parser.parse_args()
    a.out.mkdir(exist_ok=True,parents=True)
    with ThreadPoolExecutor(a.jobs) as pool:
        tasks=[pool.submit(trial,a.out,name,tag,a.starts) for name in NAMES for tag in TESTS]
        rows=[f.result() for f in tasks]
    with (a.out/'sensitivity.csv').open('w',newline='') as stream:
        writer=csv.DictWriter(stream,fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


if __name__=='__main__':
    main()
