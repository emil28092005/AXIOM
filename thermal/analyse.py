"""Summarise the independent runs in a fixed AXIOM temperature protocol."""
from argparse import ArgumentParser
from concurrent.futures import ProcessPoolExecutor
import csv
import json
from math import hypot, isfinite, sqrt
from pathlib import Path
from statistics import fmean, stdev
from audit import audit, near, common_displacement
from run import check, register, validate, ROOT, N, CONDITIONS

KEYS = ('K_virial_K','K_thermo_K','U_K','gyration_A2','I006_centroids','I006_slices',
        'first_shell_max','hcp','fcc')
MEASURES = (*KEYS,'site_A2','K_diff_K','K_halves_K','I006_halves','outside_fraction',
            'centroid_A2','common_plane_A2','free_mode_A2')


def mean_error(data):
    data = list(data)
    if not data:
        return None,None
    return fmean(data), stdev(data)/sqrt(len(data)) if len(data)>1 else None


def reference():
    with (ROOT/'reference.csv').open() as f:
        rows = list(csv.DictReader(f))
    check(len(rows)==5,'Expected five temperatures')
    result = {}
    for d,(name,t,n,_,_) in zip(rows,CONDITIONS):
        check(d['condition']==name and float(d['T_K'])==t and float(d['n_A3'])==n, 'Reference metadata')
        result[name] = {k:float(v) if v else None for k,v in d.items() if k!='condition'}
    return result


def read_one(args):
    directory, job, inspect, energy = args
    validate(directory,job)
    with (directory/'run.csv').open() as f:
        rows = list(csv.DictReader(f))
    tail = [r for r in rows if int(r['measured'])]
    check(len(tail)==job.sweeps//10, 'Production length')
    for d in rows:
        check(all(isfinite(float(v)) for k,v in d.items() if v and k!='pattern'), 'Non-finite measurement')
        check(0<=int(d['hcp']) and 0<=int(d['fcc']) and int(d['hcp'])+int(d['fcc'])<=N, 'Sites')
        for k in ('I006_centroids','I006_slices','first_shell_max','accept_shift','accept_bridge'):
            check(0<=float(d[k])<=1+1e-10,'Fraction outside 0..1')
        check(d['site_A2']!='' if job.start=='4K' else d['site_A2']=='', 'Site registration')
    summary = vars(job).copy()
    for k in KEYS:
        summary[k] = fmean(float(r[k]) for r in tail)
    registered = job.start=='4K'
    summary['site_A2'] = fmean(float(r['site_A2']) for r in tail) if registered else None
    summary['outside_fraction'] = fmean(int(r['outside'])/N for r in tail) if registered else None
    summary['centroid_A2']=summary['site_A2']-summary['gyration_A2'] if registered else None
    summary['common_plane_A2'],summary['free_mode_A2']=common_displacement(directory,job)
    summary['K_diff_K'] = summary['K_virial_K']-summary['K_thermo_K']
    for label,key in [('K_halves_K','K_virial_K'), ('I006_halves','I006_slices')]:
        mid = len(tail)//2
        summary[label] = (fmean(float(r[key]) for r in tail[mid:]) -
                          fmean(float(r[key]) for r in tail[:mid]))
    with (directory/'radial.csv').open() as f:
        g = []
        total = 0
        for i,r in enumerate(csv.DictReader(f)):
            near(.05*i+.025,r['r_A'],'Radial bin')
            pair_count = int(r['count'])
            check(pair_count>=0 and float(r['uniform_expected'])>0,'Pair count')
            total += pair_count
            near(pair_count/float(r['uniform_expected']),r['g'],'Normalized pair count')
            g.append(float(r['g']))
    check(len(g)==128 and 0<total<=len(tail)*16*N*(N-1)//2, 'Radial counts')
    differences = audit(directory,job,energy,True) if inspect or energy else None
    return summary, g, differences


def collect(results):
    ref = reference()
    rows = [r for r,g,e in results]
    groups, profiles = [], []
    for grid in ('main','half'):
        for name,t,n,p,start in CONDITIONS:
            selected = [(r,g) for r,g,e in results if r['condition']==name and r['grid']==grid]
            if not selected:
                continue
            group = dict(condition=name,grid=grid,start=start,T_K=t,n_A3=n,
                         P=p if grid=='main' else p//2,m=len(selected),classical_K=1.5*t)
            for k in MEASURES:
                group[k], group[k+'_se'] = mean_error(r[k] for r,g in selected if r[k] is not None)
            row = ref.get(name,{})
            for k in ('K_K','sigma_K','msd_A2','sigma_A2'):
                group['exp_'+k] = row.get(k)
            group['K_residual_K'] = group['K_virial_K']-row['K_K'] if row else None
            group['msd_residual_A2'] = group['site_A2']-row['msd_A2'] if row.get('msd_A2') is not None else None
            groups.append(group)
            for i,block in enumerate(zip(*(g for r,g in selected))):
                avg,se = mean_error(block)
                profiles.append(dict(condition=name,grid=grid,r_A=round(.05*i+.025,4),g=avg,g_se=se))
    return rows, groups, profiles


def compare(groups):
    by_key={(q['condition'],q['grid']):q for q in groups}
    contrasts = []
    def add(label,a,b):
        if a not in by_key or b not in by_key:
            return
        x,y = by_key[a],by_key[b]
        data = dict(name=label,left='/'.join(a),right='/'.join(b))
        for key in ('K_virial_K','I006_slices','site_A2','gyration_A2'):
            data[key] = y[key]-x[key] if None not in (x[key],y[key]) else None
            sx,sy=x[key+'_se'],y[key+'_se']
            data[key+'_se']=hypot(sx,sy) if None not in (sx,sy) else None
        contrasts.append(data)
    for name,l,r in [('temperature_and_expansion','T127','T165'),
                     ('heat_only','T127','dense'),('expand_only','dense','T165'),
                     ('initial_state','T165','restart'),('solid_warming','T050','T127')]:
        add(name,(l,'main'),(r,'main'))
    for c,*_ in CONDITIONS:
        add('refine_'+c,(c,'half'),(c,'main'))
    return contrasts


def save_csv(file, records):
    if not records:
        return
    with file.open('x',newline='') as stream:
        writer=csv.DictWriter(stream,fieldnames=list(records[0]),lineterminator='\n')
        writer.writeheader()
        writer.writerows(records)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('experiment',type=Path)
    parser.add_argument('output',type=Path,help='New directory for tables')
    parser.add_argument('--partial',action='store_true',help='Only completed chains. For monitoring.')
    parser.add_argument('--audit',action='store_true',help='Recompute poses, path spread and derivative')
    parser.add_argument('--energy',action='store_true',help='Also sum analytic potentials in Python')
    parser.add_argument('--jobs',type=int,default=1,choices=range(1,33))
    args = parser.parse_args()
    base = args.experiment
    check((base/'plan.csv').is_file(), 'Missing plan.csv')
    check(not args.output.exists(), 'Choose a new report directory')
    tasks = register(base)
    if args.partial:
        tasks=[j for j in tasks if (base/j.name/'run.csv').is_file()]
    check(bool(tasks),'No completed runs')
    batch = [(base/t.name,t,args.audit,args.energy) for t in tasks]
    if args.jobs==1:
        results = list(map(read_one,batch))
    else:
        with ProcessPoolExecutor(args.jobs) as pool:
            results = list(pool.map(read_one,batch))
    rows,groups,profiles = collect(results)
    out = args.output
    out.mkdir(parents=True)
    save_csv(out/'replicas.csv',rows)
    save_csv(out/'summary.csv',groups)
    save_csv(out/'radial.csv',profiles)
    save_csv(out/'contrasts.csv',compare(groups))
    with (out/'results.json').open('x') as stream:
        series = [dict(g,radial=[x['g'] for x in profiles if x['grid']==g['grid'] and
                                   x['condition']==g['condition']]) for g in groups]
        json.dump(dict(protocol='AXTHERM1',complete=not args.partial,series=series),
                  stream,indent=2,allow_nan=False)
        stream.write('\n')
    print(len(results),'completed chains,',sum(j.sweeps//10 for j in tasks),'production configurations')
    for d in groups:
        print(d['condition'],d['grid'],d['m'],'K/kB',round(d['K_virial_K'],4),
              'u^2',round(d['site_A2'],4) if d['exp_msd_A2'] is not None else '-',
              'I006',round(d['I006_slices'],4), 'outside',d['outside_fraction'])
    if args.energy:
        print('Maximum direct differences K and U',*(max(e[j] for _,_,e in results) for j in (0,1)))


if __name__=='__main__':
    main()
