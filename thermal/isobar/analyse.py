"""Aggregate independent NpT chains. Read the EOS only after simulation."""
from argparse import ArgumentParser
import csv
import json
from math import fsum, hypot, sqrt
from statistics import stdev
from pathlib import Path
from run import N, MASS, SAMPLE, HERE, CONDITIONS, STAGE, schedule, check, crc
from audit import audit
from material import elastic
from eos import liquid


def mean(data):
    xs=list(data)
    return fsum(xs)/len(xs)


def sem(data):
    xs=list(data)
    return stdev(xs)/sqrt(len(xs))


def reference():
    with (HERE/'reference.csv').open() as f:
        rows=list(csv.DictReader(f))
    lookup={name:(T,p) for name,T,p in CONDITIONS if name!='load'}
    result={}
    for d in rows:
        key=d['condition']
        check(lookup[key]==(float(d['T_K']),float(d['p_MPa'])),'Inconsistent pressure reference')
        result[key]=float(d['liquid_kg_m3'])
    check(lookup.keys()==result.keys(),'Incomplete reference for liquid')
    return result


def density(volumes):
    return N*MASS/mean(volumes)


def one(directory,job,source,full):
    delta=audit(directory,job,source,full)
    with (directory/'isobar.csv').open() as f:
        rows=list(csv.DictReader(f))
    start=job.warm//10
    selected=rows[start+1:]
    m=len(selected)//2
    v=[float(d['volume_A3']) for d in selected]
    v0=mean(v)
    def avg(k):
        return mean(float(row[k]) for row in selected)
    rec=dict(name=job.name,condition=job.condition,start=job.start,
             T_K=job.T_K,p_MPa=job.p_MPa,P=job.P,grid=job.grid,seed=job.seed,
             samples=len(selected),volume_A3=v0,volume_sd_A3=stdev(v),rho_kg_m3=density(v),
             first_kg_m3=density(v[:m]),last_kg_m3=density(v[m:]),
             drift_kg_m3=density(v[m:])-density(v[:m]),p_mech_MPa=avg('p_mech_MPa'),
             U_K=avg('U_K'),K_K=avg('K_virial_K'),rg2_A2=avg('gyration_A2'),
             centroid_006=avg('I006_centroids'),slice_006=avg('I006_slices'),
             fcc=avg('fcc'),hcp=avg('hcp'),
             n_min_A3=N/max(v),n_max_A3=N/min(v),
             accept=(int(rows[-1]['accepted'])-int(rows[start]['accepted']))/job.sweeps,
             limited=int(rows[-1]['limited'])-int(rows[start]['limited']),
             limited_prep=int(rows[start]['limited']),
             crc32='%08x'%crc((directory/'isobar.axn').read_bytes()))
    rec.update(elastic(job.T_K,v))
    return rec,delta


FIELDS=('rho_kg_m3','p_mech_MPa','drift_kg_m3','slice_006','centroid_006',
        'volume_A3','U_K','K_K','rg2_A2','fcc','hcp','accept','K_T_MPa','c_T_m_s')


def group(rows,target):
    first=rows[0]
    result={k:first[k] for k in ('condition','T_K','p_MPa','start','grid','P')}
    result.update(replicas=len(rows),reference_kg_m3=target)
    for k in FIELDS:
        xs=[row[k] for row in rows]
        result[k]=mean(xs)
        result[k+'_se']=sem(xs)
    rho=result['rho_kg_m3']
    result.update(bias_kg_m3=rho-target if target else None,
                  bias_pct=100*(rho/target-1) if target else None,
                  min_kg_m3=min(row['rho_kg_m3'] for row in rows),
                  max_kg_m3=max(row['rho_kg_m3'] for row in rows),
                  p_error_MPa=result['p_mech_MPa']-result['p_MPa'],
                  limited=sum(r['limited'] for r in rows),
                  limited_prep=sum(r['limited_prep'] for r in rows))
    eos=liquid(result['T_K'],result['p_MPa'])
    result.update(eos_density=eos['rho_kg_m3'],eos_K_T=eos['K_T_MPa'],eos_c_T=eos['c_T_m_s'],
                  eos_sound=eos['sound_m_s'])
    return result


def contrast(description,a,b):
    # Independent random streams, conditional on the specified two inputs.
    row={'type':description}
    for prefix,r in [('A',a),('B',b)]:
        row[prefix]='-'.join(r[k] for k in ('condition','start','grid'))
    for key in ('rho_kg_m3','p_mech_MPa','slice_006','K_K'):
        row['diff_'+key]=a[key]-b[key]
        row['se_'+key]=hypot(a[key+'_se'],b[key+'_se'])
    return row


def conclusions(data):
    ref=reference()
    groups={}
    contrasts=[]
    for key,t,p in CONDITIONS:
        for grid in ('main','half'):
            if grid=='half' and key not in ('T14','T16','T18'):
                continue
            for origin in STAGE:
                rows=[r for r in data if (r['condition'],r['start'],r['grid'])==(key,origin,grid)]
                check(len(rows)==(4 if grid=='main' else 3),'Incomplete scan')
                groups[key,origin,grid]=group(rows,ref.get(key))
                if grid=='half':
                    contrasts.append(contrast('128 minus 64',groups[key,origin,'main'],groups[key,origin,'half']))
            contrasts.append(contrast('4K minus hot',groups[key,'4K',grid],groups[key,'hot',grid]))
    for origin in STAGE:
        contrasts.append(contrast('1 MPa minus saturation',groups['load',origin,'main'],groups['T16',origin,'main']))
        contrasts.append(contrast('18 K minus 14 K',groups['T18',origin,'main'],groups['T14',origin,'main']))
    return list(groups.values()),contrasts


def save(path,rows):
    with path.open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0].keys(),lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('result',type=Path)
    parser.add_argument('--sample',type=Path,default=SAMPLE/'layers/free')
    parser.add_argument('--audit',action='store_true',help='Analytic force check of all final states')
    args=parser.parse_args()
    base=args.directory
    out=args.result
    jobs=list(schedule())
    check((base/'plan.csv').read_bytes()==(HERE/'results/plan.csv').read_bytes(),'Nonstandard plan')
    data=[]
    diffs=[]
    for i,job in enumerate(jobs,1):
        row,delta=one(base/job.name,job,args.sample/(job.start+'.axp'),args.audit)
        data.append(row)
        if delta:
            diffs.append(dict(name=job.name,abs_U_K=delta[0],abs_K_K=delta[1],abs_p_MPa=delta[2]))
        print(i,job.name,f"{row['rho_kg_m3']:.4f} kg/m3",delta or '',flush=True)
    stats,contrasts=conclusions(data)
    out.mkdir(parents=True,exist_ok=True)
    save(out/'chains.csv',data)
    save(out/'density.csv',stats)
    save(out/'contrasts.csv',contrasts)
    save(out/'liquid.csv',[dict(condition=name,p_target_MPa=p,**liquid(t,p))
                           for name,t,p in CONDITIONS])
    if args.audit:
        save(out/'audit.csv',diffs)
        for k in ('abs_U_K','abs_K_K','abs_p_MPa'):
            print('Maximum',k,max(r[k] for r in diffs))
    view={'version':1,'chains':len(jobs),'warm':jobs[0].warm,'samples':jobs[0].sweeps//10,
          'groups':stats,'contrasts':contrasts}
    (out/'results.json').write_text(json.dumps(view,indent=2,allow_nan=False)+'\n')
    print('Runs',len(data),'groups',len(stats),'contrasts',len(contrasts),
          'limited',sum(row['limited'] for row in data),'prep',sum(row['limited_prep'] for row in data))


if __name__=='__main__':
    main()
