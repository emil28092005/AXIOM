"""Direct FCI checks away from the integration mesh. No fitted corrections."""
from argparse import ArgumentParser
from concurrent.futures import ProcessPoolExecutor
import csv
import json
from pathlib import Path
from math import exp, log
from generate import solve, atom, EV, BASES, need
from pyscf.lib import param


def points():
    # Selected configurations in atomic units coincide with Table V and VI
    # of Al-Saidi, Krakauer and Zhang, JCP 126, 194105 (2007).
    r = 1.757*param.BOHR
    for basis in ('aug-cc-pvdz', 'aug-cc-pvtz'):
        yield (basis, 'literature', r, r)
    yield ('aug-cc-pvtz', 'literature', 1.4*param.BOHR, 6.*param.BOHR)
    for basis in BASES:
        yield (basis, 'symmetric', r, r)
        for k in range(32):
            yield (basis, 'isolated', .39*exp((k+.37)/32*log(5.4/.39)), None)
        for k in range(16):
            radius = .43*exp((k+.71)/16*log(5.4/.43))
            yield (basis, 'symmetric', radius, radius)
            yield (basis, 'near', radius, radius*1.013)
        for k in range(48):
            # Two coprime permutations, independent of the production grid.
            x = .37*exp((k+.43)/48*log(4.7/.37))
            y = .37*exp(((13*k+23)%48+.61)/48*log(5.35/.37))
            yield (basis, 'interior', x, y)
        for k in range(10):
            yield (basis, 'taper', .44+.155*k, 5.57+.098*k)
        # Direct FCI central differences (h and h/2) for gradient verification.
        for x,y in [(.42,1.31),(.74,2.77),(.89,.93),(2.09,2.01),(4.1,3.8)]:
            for delta in [0.,-.0002,.0002,-.0001,.0001]:
                yield (basis, 'gradient', x+delta, y)


def evaluate(task):
    directory,index,configuration = task
    p = directory/f'validation-{index:04}.json'
    if p.exists():
        result = json.loads(p.read_bytes())
        need(result[:4]==list(configuration), 'Incompatible validation cache')
        return result
    basis,kind,x,y = configuration
    e,s2,guard,err = solve(x,y,basis)
    h = atom(basis)
    v = (e-(2 if y is None else 3)*h)*EV
    result = [*configuration,h,e,v,s2,guard,err]
    tmp = p.with_suffix('.next')
    tmp.write_text(json.dumps(result,allow_nan=False))
    tmp.replace(p)
    return result


if __name__=='__main__':
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('--jobs',type=int,default=2,choices=range(1,9))
    args = parser.parse_args()
    args.folder.mkdir(exist_ok=True,parents=True)
    jobs = [(args.folder,i,cfg) for i,cfg in enumerate(points())]
    # Process the two largest augmented-basis points last on a cold run.
    work = sorted(jobs,key=lambda task:task[2][0]=='aug-cc-pvtz')
    with ProcessPoolExecutor(args.jobs) as pool:
        by_key = dict(zip([task[1] for task in work],pool.map(evaluate,work),strict=True))
    results = [by_key[i] for i in range(len(jobs))]
    with (args.folder/'checkpoints.csv').open('w',newline='') as stream:
        writer = csv.writer(stream,lineterminator='\n')
        writer.writerow(['basis','set','x_A','y_A','H_Ha','total_Ha','V_eV',
                         'S2','spin_check','max_overlap_error'])
        writer.writerows(results)
    print(len(results),'direct FCI calculations')
    for s in results[:4]:
        print(s)
