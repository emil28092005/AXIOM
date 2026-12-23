"""Audit open 96-molecule PIMC and RPMD without loading native libraries."""
from argparse import ArgumentParser
from concurrent.futures import ProcessPoolExecutor
import csv
import json
from math import cos, dist, fsum, hypot, isfinite, log, pi, sqrt
from pathlib import Path
from statistics import stdev
import sys
from zlib import crc32

from openmotion import Trajectory
from paths import CASES, centres, label, radial, read_paths, settings
from read import Recording, check, graph, Sample
from series import NAMES

N = 96
KB = 8.617333262145e-5
M = 2*1.00782503223*103.64269652680505
LAMBDA = 12.03302473882789
GEOMETRY = 'Rg_A,spread_A,max_R_A,largest,edges,mean_slice_group,whole_slices,marker,nearest_A,cx,cy,cz'
SAMPLE = 'sweep,K_K,U_K,E_K,translations,bridges,'+GEOMETRY
MOTION = 'fs,Kext_eV,springs_eV,U_eV,Hext_eV,work_eV,residual_eV,'+GEOMETRY+',vx,vy,vz'


def near(x, y, name, tol=1.e-8):
    check(abs(x-y) <= tol, f'{name} differs. Native {x}, direct {y}')


def mean(values):
    seq = list(values)
    return fsum(seq)/len(seq)


def dot(a,b):
    return fsum(x*y for x,y in zip(a,b,strict=True))


def table(path, columns, last):
    with path.open() as stream:
        reader = csv.DictReader(stream)
        check(reader.fieldnames == columns.split(','), 'Header mismatch in '+str(path))
        fields = reader.fieldnames
        data = [{k: float(v) for k,v in row.items()} for row in reader]
    check(len(data)==last//10+1, 'Incomplete table')
    for n,row in enumerate(data):
        check(row[fields[0]]==10*n and all(map(isfinite,row.values())), 'Invalid data or time')
        check(1<=row['largest']<=N and 1<=row['mean_slice_group']<=N and 0<=row['whole_slices']<=1,
              'Invalid cluster summary')
    return data


def spatial(row, r, marker, slices=None):
    f = Sample(r, (), 0., 0., 0.)
    check(row['marker']==marker, 'Wrong molecular identity')
    near(row['Rg_A'],f.radius,'Gyration radius')
    near(row['nearest_A'],f.nearest(marker),'Min distance')
    near(dist(f.center, tuple(row[k] for k in ('cx','cy','cz'))),0.,'Center')
    c = f.center
    near(row['max_R_A'],max(dist(point,c) for point in r),'Radial extent')
    components = graph(r)
    check(int(row['largest'])==components[0]==row['largest'],'Centroid connectivity mismatch')
    links = sum(dist(x,y)<=5.5 for k,x in enumerate(r) for y in r[:k])
    check(row['edges']==links,'Contact count')
    if slices is not None:
        spread = sqrt(mean(dist(x,y)**2 for plane in slices for x,y in zip(plane,r,strict=True)))
        near(row['spread_A'],spread,'Bead radius')
        sizes = [graph(plane)[0] for plane in slices]
        near(row['mean_slice_group'],mean(sizes),'Largest group by slice')
        near(row['whole_slices'],sizes.count(N)/len(sizes),'Whole group fraction')
    return components


def energy(slices, T):
    # Test the force/virial from the analytic SG expression. No images,
    # bulk correction, cutoff, Rattle table or fixed-packet convolution.
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'isobar'))
    from audit import sg
    r = centres(slices)
    u = internal = 0.
    for plane in slices:
        for i,(x,y,z) in enumerate(plane):
            a,b,c = r[i]
            for j in range(i):
                w,v,t = plane[j]
                q,h,l = r[j]
                dx,dy,dz = x-w,y-v,z-t
                radius = sqrt(dx*dx+dy*dy+dz*dz)
                check(radius>1.5,'Hard overlap in PIMC')
                value,gradient = sg(radius)
                u += value
                internal += gradient*(dx*(dx-a+q)+dy*(dy-b+h)+dz*(dz-c+l))/radius
    return u/(len(slices)*N),1.5*T+internal/(2*len(slices)*N)


def initial_velocity(seed,p,T):
    # Recreate every extended velocity, including all random draws.
    mask = (1<<64)-1
    def uniform():
        nonlocal seed
        seed = (seed+0x9e3779b97f4a7c15)&mask
        v = (0xbf58476d1ce4e5b9*(seed^(seed>>30)))&mask
        v = (0x94d049bb133111eb*(v^(v>>27)))&mask
        return (((v^(v>>31))>>12)+.5)/2**52
    def normal():
        return sqrt(-2*log(uniform()))*cos(2*pi*uniform())*sqrt(KB*T*p/M)
    velocities = [[tuple(normal() for _ in range(3)) for _ in range(N)] for _ in range(p)]
    drift = [mean(q[k] for row in velocities for q in row) for k in range(3)]
    return [[tuple(a-b for a,b in zip(v,drift)) for v in row] for row in velocities]


def invariants(r,v,T):
    p = len(r)
    kin = .5*M*fsum(dot(a,a) for row in v for a in row)/p
    elastic = (p*T)**2*KB/(4*LAMBDA*p)*fsum(
        dist(a,b)**2 for j,row in enumerate(r) for a,b in zip(row,r[j-1],strict=True))
    spin = tuple(fsum(x[i]*y[j]-x[j]*y[i] for xrow,vrow in zip(r,v,strict=True)
                      for x,y in zip(xrow,vrow,strict=True))/p
                 for i,j in [(1,2),(2,0),(0,1)])
    return kin,elastic,spin


def analyse_sample(data,case,packet,header,rows,full):
    name,p,repeat = case
    checksum,ft,p0,sweeps,T,seed = header
    check((crc32(packet.blob[:-4]),10000,p,3600,4.2,settings(case)[0])==header,
          'Wrong packet, sample seed or relaxation settings')
    source = packet.frame(ft)
    marker,_ = radial(source.r,0)
    spatial(data[0],source.r,marker)
    near(data[0]['spread_A'],0.,'Initial width')
    near(data[0]['K_K'],1.5*T,'Initial kinetic estimate')
    check(data[0]['mean_slice_group']==data[0]['largest'],'Coincident paths mismatch')
    last = data[-1]
    spatial(last,centres(rows),marker,rows)
    du=dk=0.
    if full:
        u0,_ = energy([source.r],T)
        near(data[0]['U_K'],u0,'Potential at transfer',1.e-4)
        u,k = energy(rows,T)
        near(last['U_K'],u,'Open potential',1.e-4)
        near(last['K_K'],k,'Open kinetic estimator',.003)
        du,dk = abs(last['U_K']-u),abs(last['K_K']-k)
    for row in data:
        near(row['E_K'],row['K_K']+row['U_K'],'Energy sum')
        check(0<=row['translations']<=1 and 0<=row['bridges']<=1 and row['marker']==marker,
              'Invalid PIMC diagnostics')
    selected = data[121:]
    out = dict(source=name,P=p,repeat=repeat,seed=seed,records=len(selected),
               packet_A=source.radius,last_A=last['Rg_A'],last_group=int(last['largest']),
               min_group=int(min(d['largest'] for d in selected)),
               translations=last['translations'],bridges=last['bridges'])
    for k in ('K_K','U_K','E_K','Rg_A','spread_A','mean_slice_group','whole_slices'):
        out[k]=mean(d[k] for d in selected)
    out['E_drift_K'] = mean(d['E_K'] for d in selected[120:])-mean(d['E_K'] for d in selected[:120])
    return out,dict(sample_delta_U_K=du,sample_delta_K_K=dk)


def analyse_motion(directory,case,header,rows,v0,potential,speed,fs,sub,full):
    z = Trajectory(directory)
    name,p,repeat = case
    tseed,vseed = settings(case)
    r = centres(rows)
    target,dv = radial(r,speed)
    check(header==(z.crc,z.source_fs,z.p,z.sweeps,z.temperature,z.seed)
          and (fs,sub,target,vseed)==(z.fs,z.substeps,z.target,z.vseed) and dist(dv,z.kick)<1.e-9,
          'Wrong branch, kick or source in '+str(directory))
    data = table(directory/'motion.csv',MOTION,fs)
    first = data[0]
    idx = target-1
    kick = tuple(x/100000 for x in dv)
    vstart = [list(row) for row in v0]
    for v in vstart:
        v[idx] = tuple(x+y for x,y in zip(v[idx],kick))
    vcom = centres(vstart)
    f = z.frame(0)
    check(max(map(dist,r,f.r))<1.e-11 and max(map(dist,vcom,f.v))<1.e-12,'RPMD launch')
    v = centres(v0)[idx]
    work = M*(dot(v,kick)+.5*dot(kick,kick))
    near(first['U_eV'],potential*N*KB,'Potential at transition')
    kin,spr,L = invariants(rows,vstart,z.temperature)
    near(first['Kext_eV'],kin,'Initial kinetic term')
    near(first['springs_eV'],spr,'Initial springs')
    kin,spr,spin = invariants(z.positions,z.velocities,z.temperature)
    angular = dist(spin,L)
    near(angular,0.,'Angular momentum')
    last = data[-1]
    near(last['Kext_eV'],kin,'Final kinetic term')
    near(last['springs_eV'],spr,'Final springs')
    Udiff = 0.
    if full:
        Udiff = abs(energy(z.positions,z.temperature)[0]*KB*N-last['U_eV'])
        near(Udiff,0.,'Potential from all final open paths',1.e-6)
    max_center = max_drift = 0.
    c0 = f.center
    drift = tuple(k/N for k in kick)
    for row,frame in zip(data,z.frames(),strict=True):
        check(row['fs']==frame.t,'Time stamps')
        near(row['work_eV'],work,'Work')
        H = row['Kext_eV']+row['U_eV']+row['springs_eV']
        near(row['Hext_eV'],H,'Extended energy')
        near(row['residual_eV'],H-first['Hext_eV'],'Change in extended energy')
        max_center = max(max_center,dist(frame.center,[a+b*frame.t for a,b in zip(c0,drift)]))
        max_drift = max(max_drift,dist(frame.drift,drift))
        near(dist(frame.drift,[row[k] for k in ('vx','vy','vz')]),0.,'Total velocity')
        if frame.t in (0,fs) or full:
            group = spatial(row,frame.r,target,rows if frame.t==0 else z.positions if frame.t==fs else None)
    near(max_center,0.,'Center-of-mass motion',1.e-7)
    near(max_drift,0.,'Momentum',1.e-11)
    all96 = int(all(row['largest']==96 for row in data))
    isolated = int(group==[95,1] and last['nearest_A']>=10.)
    risk = max(abs(row['residual_eV']) for row in data)
    obs = dict(source=name,P=p,repeat=repeat,fs=fs,dt_fs=1/sub,seed=vseed,
               marker=target,dv_m_s=speed,work_meV=1000*work,group=int(group[0]),
               min_group=int(min(d['largest'] for d in data)),whole=all96,escape=isolated,
               nearest_A=last['nearest_A'],first_Rg_A=first['Rg_A'],last_Rg_A=last['Rg_A'],
               mean_slice_group=mean(d['mean_slice_group'] for d in data),
               whole_slices=mean(d['whole_slices'] for d in data),
               final_slice_group=last['mean_slice_group'],max_residual_eV=risk,
               crc32=f'{crc32(z.data[:-4]):08x}')
    audit = dict(source=label(case),run=directory.name,delta_U_eV=Udiff,
                 max_CM_A=max_center,max_drift_A_fs=max_drift,angular_A2_fs=angular)
    return obs,audit,z


def process(task):
    source,root,case,full = task
    name,p,repeat = case
    directory = root/label(case)
    packet = Recording(source/(name+'-cool.axu'))
    zpath = directory/'start/paths.axz'
    header,rows = read_paths(zpath)
    data = table(zpath.with_name('sample.csv'),SAMPLE,3600)
    sample,errors = analyse_sample(data,case,packet,header,rows,full)
    motion,grid,audit = [],[],[]
    if repeat==1:
        v0 = initial_velocity(settings(case)[1],p,4.2)
        def branch(key, speed,fs,sub):
            rec,quality,raw = analyse_motion(directory/key,case,header,rows,v0,data[-1]['U_K'],
                                             speed,fs,sub,full)
            quality.update(errors)
            audit.append(quality)
            return rec,raw
        if p==128:
            for speed in (0,500,1200):
                result,raw = branch('k'+str(speed),speed,5000,2)
                motion.append(result)
                if speed==0:control = raw
                else:
                    check(raw.frame(0).r==control.frame(0).r,'Unpaired initial positions')
                    for j,(a,b) in enumerate(zip(raw.frame(0).v,control.frame(0).v),1):
                        if j!=result['marker']:check(a==b,'Unpaired initial velocities')
                    result['escape'] *= motion[0]['group']==96
        if name=='demo':
            grids = {}
            if p==128:
                grids[2] = control
            for sub in ((1,4) if p==128 else (2,)):
                _,grids[sub] = branch('grid'+str(sub),0,1000,sub)
            for sub,z in sorted(grids.items()):
                path = directory/('k0' if sub==2 and p==128 else 'grid'+str(sub))/'motion.csv'
                steps = table(path,MOTION,z.fs)[:101]
                tip = steps[-1]
                err = max(abs(d['residual_eV']) for d in steps)
                diffs = list(map(dist,z.frame(1000).r,grids[max(grids)].frame(1000).r))
                grid.append(dict(P=p,dt_fs=1/sub,fs=1000,group=int(tip['largest']),
                                 Rg_A=tip['Rg_A'],spread_A=tip['spread_A'],max_residual_eV=err,
                                 rms_vs_quarter_A=sqrt(mean(d*d for d in diffs)) if p==128 else None,
                                 max_vs_quarter_A=max(diffs) if p==128 else None))
    else:
        audit.append(dict(source=label(case),run='start',delta_U_eV=None,max_CM_A=None,
                          max_drift_A_fs=None,angular_A2_fs=None,**errors))
    return sample,motion,grid,audit


def summary(samples,records):
    demo = {}
    for p in (64,128,256):
        group = [d for d in samples if d['source']=='demo' and d['P']==p]
        demo[str(p)] = dict(E_K=mean(d['E_K'] for d in group),
                            SE_K=stdev([d['E_K'] for d in group])/sqrt(len(group)),
                            Rg_A=mean(d['Rg_A'] for d in group),
                            rms_path_A=mean(d['spread_A'] for d in group))
    independent = [d for d in samples if d['source']!='demo']
    report = dict(demo=demo,n=len(independent),E_K=mean(d['E_K'] for d in independent),
                  E_SE_K=stdev([d['E_K'] for d in independent])/sqrt(len(independent)),
                  all_prepared=sum(d['min_group']==96 for d in independent),
                  p_mean_slice=mean(d['whole_slices'] for d in independent))
    for k in (0,500,1200):
        group = [d for d in records if d['source']!='demo' and d['dv_m_s']==k]
        report[str(k)] = dict(n=len(group),whole=sum(d['whole'] for d in group),
                              escape=sum(d['escape'] for d in group),
                              min_end=min(d['group'] for d in group),
                              min_gap_A=min(d['nearest_A'] for d in group),
                              max_gap_A=max(d['nearest_A'] for d in group),
                              mean_group=mean(d['mean_slice_group'] for d in group),
                              whole_slices=mean(d['whole_slices'] for d in group),
                              max_dE_eV=max(d['max_residual_eV'] for d in group))
    return report


def save(name,rows):
    with name.open('w',newline='') as stream:
        writer=csv.DictWriter(stream,fieldnames=rows[0].keys(),lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path,help='Directory with the 13 primary cooled packet records')
    parser.add_argument('paths',type=Path,help='Output directory from paths.py')
    parser.add_argument('out',type=Path)
    parser.add_argument('--audit',action='store_true',help='Direct analytic energies and all contact graphs')
    parser.add_argument('--jobs',type=int,choices=range(1,9),default=1)
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True,parents=True)
    samples,motion,grid,audit = [],[],[],[]
    todo = [(args.source,args.paths,case,args.audit) for case in CASES]
    with ProcessPoolExecutor(args.jobs) as pool:
        for i,(sample,branch,test,quality) in enumerate(pool.map(process,todo),1):
            samples.append(sample)
            motion.extend(branch)
            grid.extend(test)
            audit.extend(quality)
            print(i, sample['source'], sample['P'], 'E/N', round(sample['E_K'],4), 'K', flush=True)
    check(len(motion)==39 and len(grid)==5 and len(samples)==21,'Missing results')
    report = summary(samples,motion)
    save(args.out/'paths.csv',samples)
    save(args.out/'rpmd.csv',motion)
    save(args.out/'grid.csv',sorted(grid,key=lambda d:(d['P'],d['dt_fs'])))
    if args.audit:
        save(args.out/'paths-audit.csv',audit)
    text = json.dumps(report,indent=2,allow_nan=False)
    (args.out/'paths.json').write_text(text+'\n')
    print(text)


if __name__=='__main__':
    main()
