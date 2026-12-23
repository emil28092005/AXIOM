"""Analyse all vacuum branches, including pre-release and uncooled controls."""
from argparse import ArgumentParser
import csv
import json
from math import dist, hypot
from pathlib import Path
from statistics import mean
from read import Recording, PERIOD, check, graph
from series import BRANCHES, NAMES
from vacuum96 import World, N


def write_csv(path,rows):
    with path.open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def columns(f):
    return dict(fs=f.time_fs,K=f.kinetic_K/N,Z=f.localization_K/N,U=f.potential_K/N,
                E=f.energy/N,heat=f.heat_K/N,work=f.work_K/N,residual=f.residual_K/N,
                radius=f.radius_A,largest=f.largest,groups=f.groups,edges=f.edges)


def paired(group):
    c=group['cool']
    release=c.frame(10000)
    center=release.center
    target=max(range(1,N+1),key=lambda i:dist(release.r[i-1],center))
    for k,s in group.items():
        check(s.initial==c.initial==s.frame(0) and s.seeds==c.seeds and s.p==c.p and s.e==c.e,
              'Source mismatch')
        check(s.fs==30000 and (s.sigma,s.tau1,s.tau2,s.substeps)==(.4,20.,800.,2)
              and s.release==(0 if k=='gas' else 10000),'Unexpected protocol')
        if k in ('cool','gas'):
            check(not s.hits,'Unexpected impulse')
            continue
        check(s.hits==1 and s.interval(0,9980)==c.interval(0,9980),'Not a common trajectory')
        a=s.frame(10000)
        t,i,*data=s.events[0]
        speed=500 if k=='slow' else 1200
        check(t==10000 and i==target and a.r==release.r and a.heat==release.heat,
              'Unexpected target or time')
        d=[v-w for v,w in zip(release.r[i-1],center)]
        u=[x*speed/hypot(*d) for x in d]
        check(dist(u,data[:3])<1.e-9 and abs((a.kinetic-release.kinetic)-a.work)<1.e-7 and
              abs(data[3]-a.work)<1.e-7,'Incorrect impulse or work')
        for j in range(1,N+1):
            v=[x+1.e-5*y for x,y in zip(release.v[j-1],u)] if j==target else release.v[j-1]
            check(dist(a.v[j-1],v)<1.e-15,'Impulse changed another molecule')
    return target


def metrics(root,name,tag,s,id,group,details,full):
    end=s.frame(30000)
    shapes=[graph(end.r,h) for h in (4.8,5.5,6.)]
    free=s.frame(10000)
    c,v,l=free.center,free.drift,free.spin
    dx=dv=dl=0.
    smallest48=smallest55=smallest60=N
    worst=-1.e10
    last=first=None
    reference=group['cool']
    max_residual=free_residual=0.
    largest_gap=nearest_at_impact=free.nearest(id)
    min_radius=max_radius=free.radius
    all_in=0
    with World(s.path) as w:
        ref=w.frame(10000)
        for f in w.frames():
            t=f.time_fs
            max_residual=max(max_residual,abs(f.residual_K/N))
            if t==0:
                first=f
            last=f
            if details is not None:
                details.append(dict(source=name,arm=tag,target=id,**columns(f)))
            if t<10000:
                continue
            x=s.frame(t)
            check(f.heat_K==x.heat==free.heat and x.work==free.work and
                  abs(x.kinetic-f.kinetic_K)<1.e-7,'Changed bath, work or kinetic energy')
            gap=x.nearest(id)
            largest_gap=max(largest_gap,gap)
            predicted=tuple(a+(t-10000)*b for a,b in zip(c,v))
            dx=max(dx,dist(x.center,predicted))
            dv=max(dv,dist(x.drift,v))
            dl=max(dl,dist(x.spin,l))
            min_radius=min(min_radius,f.radius_A)
            max_radius=max(max_radius,f.radius_A)
            free_residual=max(free_residual,abs((f.energy-ref.energy)/N))
            worst=max(worst,f.energy/N)
            smallest55=min(smallest55,f.largest)
            all_in+=int(f.largest==N)
            if full or tag=='cool' or t%1000==0:
                d=graph(x.r)
                check((d[0],len(d))==(f.largest,f.groups),'Connectivity mismatch')
                if tag=='cool':
                    smallest48=min(smallest48,graph(x.r,4.8)[0])
                    smallest60=min(smallest60,graph(x.r,6.)[0])
    check(dx<1.e-6 and dv<1.e-10 and dl<1.e-8,'Momentum or angular momentum mismatch')
    return dict(source=name,arm=tag,target=id,E0_K=first.energy/N,E10_K=ref.energy/N,E30_K=last.energy/N,
                worst_free_E_K=worst,heat_K=last.heat_K/N,work_K=last.work_K/N,
                balance_K=max_residual,free_drift_K=free_residual,center_error_A=dx,
                drift_error_A_fs=dv,angular_error_A2_fs=dl,R0_A=first.radius_A,R10_A=ref.radius_A,
                R30_A=last.radius_A,R_min_A=min_radius,R_max_A=max_radius,
                nearest10_A=nearest_at_impact,nearest30_A=end.nearest(id),max_nearest_A=largest_gap,
                min48=smallest48 if tag=='cool' else '',min55=smallest55,
                min60=smallest60 if tag=='cool' else '',end48=shapes[0][0],end55=shapes[1][0],
                end60=shapes[2][0],groups30=len(shapes[1]),whole_frames=all_in,
                intact=int(smallest55==N and worst<0),
                ejected=int(shapes[1]==[95,1] and end.nearest(id)>=10 and
                            graph(reference.frame(30000).r)==[N]))


def report(rows):
    results={}
    for tag in BRANCHES:
        items=[x for x in rows if x['source']!='demo' and x['arm']==tag]
        results[tag]=dict(n=len(items),intact=sum(x['intact'] for x in items),
                          ejected=sum(x['ejected'] for x in items),last_whole=sum(x['end55']==N for x in items))
        for key in ('E10_K','E30_K','balance_K','free_drift_K','min55','end55','R30_A','nearest30_A'):
            vals=[x[key] for x in items]
            results[tag][key]=[min(vals),mean(vals),max(vals)]
    return results


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('input',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--audit',action='store_true',help='Recompute all four contact graphs at every frame after 10 ps')
    args=parser.parse_args()
    args.output.mkdir(exist_ok=True,parents=True)
    records=[]
    seen=set()
    for name in NAMES:
        group={tag:Recording(args.input/(name+'-'+tag+'.axu')) for tag in BRANCHES}
        id=paired(group)
        seeds=group['cool'].seeds
        check(not seen.intersection(seeds),'Shared source chambers')
        seen.update(seeds)
        details=[] if name=='demo' else None
        for tag,item in group.items():
            records.append(metrics(args.input,name,tag,item,id,group,details,args.audit))
        if details:
            write_csv(args.output/'demo.csv',details)
        print(name,id,'done',flush=True)
    write_csv(args.output/'series.csv',records)
    results=report(records)
    (args.output/'summary.json').write_text(json.dumps(results,indent=2)+'\n')
    print({k:(v['intact'],v['ejected']) for k,v in results.items()})


if __name__=='__main__':
    main()
