"""Run a deterministic scattering grid, including every negative delay."""
from argparse import ArgumentParser
from concurrent.futures import ProcessPoolExecutor
import csv
from functools import lru_cache
import json
from pathlib import Path
from statistics import median

from triad import BASES, Shot, Surface, check, diagnose

ENERGY = (.05, .125, .25, .5, 1., 1.3, 1.5, 1.8, 2., 2.5)
DELAYS = tuple(sorted(set([i/2 for i in range(-160,161)]+[i/20 for i in range(-20,21)])))
STEPS = (.02, .01, .005)
HORIZON = 800
EXTENDED = 2400
SURFACE = lru_cache(maxsize=2)(Surface)


def save(path,rows):
    path.parent.mkdir(parents=True,exist_ok=True)
    tmp = path.with_suffix('.next')
    with tmp.open('w',newline='') as stream:
        writer=csv.DictWriter(stream,fieldnames=rows[0].keys(),lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)
    tmp.replace(path)


def trajectories(args):
    basis,atoms,energy,delay = args
    surface = SURFACE(basis)
    start = Shot(energy,delay,atoms).initial()
    e0 = (len(atoms)-1)*energy
    rows = []
    for dt in STEPS:
        last = surface.last(start,dt,round(HORIZON/dt))
        status = diagnose(last)
        first = status['outcome']
        fs = HORIZON
        if first=='pending':
            last = surface.last(last,dt,round((EXTENDED-HORIZON)/dt))
            status = diagnose(last)
            fs = EXTENDED
        rows.append(dict(basis=basis,atoms=atoms,energy_eV=energy,delay_fs=delay,
                         dt_fs=dt,fs=fs,first=first,**status,
                         dE_eV=last[11]+last[12]-e0,dP_eV_fs_A=last[18],
                         r12_A=last[4]-last[3],r23_A=(last[5]-last[4] if len(atoms)==3 else None)))
    if atoms=='HH':
        for row in rows:
            row['dP_eV_fs_A'] -= surface.last(start,0.,0)[18]
    return rows


def cases(basis):
    for e in ENERGY:
        yield (basis,'HH',e,0.)
        for t in DELAYS:
            yield (basis,'HHH',e,t)


def extract(path,basis):
    with path.open() as stream:
        rows=list(csv.DictReader(stream))
    check(len(rows)==(len(DELAYS)+1)*len(ENERGY)*len(STEPS),'Missing cases')
    grid={}
    for task in cases(basis):
        for dt in STEPS:
            row=rows[len(grid)]
            key=(task[0],task[1],task[2],task[3],dt)
            check((row['basis'],row['atoms'],float(row['energy_eV']),float(row['delay_fs']),
                   float(row['dt_fs']))==key,'Wrong case')
            check(row['outcome'] in ('12','23','free','pending'),'Unknown outcome')
            if row['outcome'] in ('12','23'):
                check(float(row['internal_eV'])<0 and
                      abs(float(row['internal_eV'])+float(row['relative_eV'])
                          -2*task[2]-float(row['dE_eV']))<2.e-8,'Open energy ledger')
            grid[key]=row
    return grid


def counts(rows):
    return {key:sum(row['outcome']==key for row in rows)
            for key in ('12','23','free','pending')}


def analyse(root):
    table={}
    groups=[]
    report={}
    for basis in BASES:
        path=root/(basis+'-sweep.csv')
        if not path.is_file():
            continue
        data=extract(path,basis)
        table.update(data)
        for dt in STEPS:
            for e in ENERGY:
                group=[data[basis,'HHH',e,d,dt] for d in DELAYS]
                groups.append(dict(basis=basis,step_fs=dt,eV=e,n=len(group),**counts(group),
                                   initial_pending=sum(x['first']=='pending' for x in group),
                                   max_abs_dE_eV=max(abs(float(x['dE_eV'])) for x in group)))
        for dt in STEPS:
            rows=[r for k,r in data.items() if k[1]=='HHH' and k[-1]==dt]
            symmetry={'12':'23','23':'12','free':'free','pending':'pending'}
            diffs=[]
            changed=0
            mirror=0
            for r in rows:
                e,t=float(r['energy_eV']),float(r['delay_fs'])
                f=data[basis,'HHH',e,t,STEPS[-1]]
                m=data[basis,'HHH',e,-t,dt]
                mirror+=int(symmetry[r['outcome']]!=m['outcome'])
                if r['outcome']!=f['outcome']:
                    changed+=1
                elif r['internal_eV']:
                    diffs.append(abs(float(r['internal_eV'])-float(f['internal_eV'])))
            report[basis+'-'+str(dt)]=dict(n=len(rows),**counts(rows),
                first_pending=sum(r['first']=='pending' for r in rows),
                mirrors_differ=mirror,changes_vs_finest=changed,
                max_diff_bound_eV=max(diffs),median_diff_bound_eV=median(diffs),
                max_abs_dE_eV=max(abs(float(r['dE_eV'])) for r in rows),
                max_abs_dP_eV_fs_A=max(abs(float(r['dP_eV_fs_A'])) for r in rows))
        controls=[r for k,r in data.items() if k[1]=='HH']
        report[basis+'-HH']=dict(n=len(controls),**counts(controls))
    if len(table)==len(ENERGY)*(len(DELAYS)+1)*len(STEPS)*2:
        paired=[]
        differences=[]
        for e in ENERGY:
            for d in DELAYS:
                a,b=(table[t,'HHH',e,d,STEPS[-1]] for t in BASES)
                fields=dict(eV=e,fs=d,small=a['outcome'],large=b['outcome'],
                            Eint_DZ_eV=a['internal_eV'],Eint_TZ_eV=b['internal_eV'])
                paired.append(fields)
                if a['outcome']==b['outcome'] and a['internal_eV']:
                    differences.append(abs(float(a['internal_eV'])-float(b['internal_eV'])))
        report['comparison']=dict(n=len(paired),changed=sum(t['small']!=t['large'] for t in paired),
            both_bound=len(differences),max_abs_delta_eV=max(differences),
            median_abs_delta_eV=median(differences))
        save(root/'comparison.csv',paired)
    save(root/'counts.csv',groups)
    text=json.dumps(report,indent=2,allow_nan=False)
    (root/'survey.json').write_text(text+'\n')
    print(text)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('destination',type=Path)
    parser.add_argument('--basis',choices=BASES,nargs='+',default=list(BASES))
    parser.add_argument('--analyse-only',action='store_true')
    parser.add_argument('--jobs',type=int,default=3,choices=range(1,17))
    args=parser.parse_args()
    if not args.analyse_only:
        for basis in args.basis:
            rows=[]
            tasks=list(cases(basis))
            with ProcessPoolExecutor(args.jobs) as pool:
                for i,result in enumerate(pool.map(trajectories,tasks,chunksize=4),1):
                    rows.extend(result)
                    if i%100==0 or i==len(tasks):
                        print(basis,i,'of',len(tasks),flush=True)
            save(args.destination/(basis+'-sweep.csv'),rows)
    analyse(args.destination)
