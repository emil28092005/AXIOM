"""Audit one or more completed creation runs from numeric checkpoints.

No Rattle execution needed to verify previously recorded peaks. This
recomputes them with the C implementation from the complete AXQ paths.
"""
import argparse
import base64
import csv
import json
import math
from pathlib import Path
import statistics
import tempfile
from hold import scan, Cryo
from axiom import World, Plasma
from journal import solid
from peaks import directions, FAMILIES
from isotherm import medium
from prepare import gas_seeds
from echo import arrival, locate, RADIUS, DX, DT


def table(path):
    with path.open() as fp:
        return list(csv.DictReader(fp))


def frames(root,index):
    return [json.loads(row) for row in (root/f'frames/{index}.jsonl').read_text().splitlines()]


def check(test,msg):
    if not test:
        raise ValueError(msg)


def near(a,b):
    if not math.isclose(float(a),float(b),rel_tol=1.e-10,abs_tol=1.e-11):
        raise ValueError(f'Values differ: {a} versus {b}')


def motion(root,q):
    """Check all saved mass centres against eight AXM files and all P slices."""
    from contextlib import ExitStack
    from crystal import load_feed
    from axiom import Motion
    from join import KB
    source=root/'origin'
    info=json.loads((source/'motion.json').read_text())
    check(info==json.loads((source/'summary.json').read_text())['motion'],'Motion summary')
    with ExitStack() as stack:
        cells,gas=load_feed(source/'feed',stack)
        m=stack.enter_context(Motion(cells,gas,info['gap_A']))
        initial=m.frame
        mass=2*cells[0].config.mass
    # Compute independently from coordinates and velocities in extended XYZ.
    table_md=table(source/'motion.csv')
    shown=frames(root,7)
    check(len(table_md)==len(shown)==261,'Missing COM frames')
    peak=free=momentum=0.
    with (source/'motion.xyz').open() as fp:
        for i,(r,row) in enumerate(zip(table_md,shown)):
            check(fp.readline().strip()=='32','Incomplete COM data')
            length=float(fp.readline().split('"')[1].split()[0])
            near(length,r['box_A'])
            near(length,row['box'])
            near(row['x'],25*i)
            near(25*i,r['time_fs'])
            near(r['step'],100*i)
            check(row['stage']==r['phase'],'Compression phase')
            sites=[]
            v=[]
            for n in range(32):
                data=fp.readline().split()
                check(len(data)==9 and data[0]=='X' and list(map(int,data[-2:]))==
                      list(initial.proton[2*n:2*n+2]),'Wrong pair in XYZ')
                sites.append(tuple(map(float,data[1:4])))
                v.append(tuple(map(float,data[4:7])))
                check(list(map(lambda x:round(x,7),sites[-1]))==row['pos'][n],'Wrong visible COM')
                if i==0:
                    near(math.dist(sites[-1],initial.position[n]),0)
                    near(math.dist(v[-1],initial.velocity[n]),0)
            kinetic=.5*mass*103.64269652680505*sum(x*x for p in v for x in p)
            p=[mass*sum(c) for c in zip(*v)]
            momentum=max(momentum,math.dist(p,initial.momentum))
            near(math.dist(p,[float(r[k]) for k in ('px','py','pz')]),0)
            near(kinetic,r['kinetic_eV'])
            relative=kinetic-.5*103.64269652680505*sum(x*x for x in p)/(32*mass)
            near(2*relative/(93*KB),row['T'])
            near(row['T'],r['temperature_K'])
            near(row['Q'],r['q6'])
            near(kinetic+float(r['potential_eV']),row['E'])
            balance=row['E']-float(r['work_eV'])-float(r['heat_eV'])
            near(balance,r['balance_eV'])
            near(balance-initial.balance,row['drift'])
            peak=max(peak,abs(balance-initial.balance))
            if i==240:
                ref=balance
            if i>240:
                near(r['heat_eV'],table_md[240]['heat_eV'])
                near(r['work_eV'],table_md[240]['work_eV'])
                free=max(free,abs(balance-ref))
        check(not fp.read().strip(),'Extra compression frames')
    near(info['max_drift_eV'],peak)
    near(info['max_free_drift_eV'],free)
    check(momentum<1e-10 and free<1e-4 and peak<.005,'Unstable COM trajectory')
    for path,p in zip(q.paths(),sites):
        check(all(tuple(point)==p for point in path),'Lost position on projection')
    near(KB*q.sample.potential_K*32,r['potential_eV'])
    check(shown[-1]['pos']==frames(root,3)[0]['pos'],'Preview handoff moved a molecule')


def inventory(root,plan):
    source=root/'origin'
    info=json.loads((source/'summary.json').read_text())
    feed=source/'feed'
    cells=table(feed/'cells.csv')
    events=table(feed/'emission.csv')
    history=table(feed/'pairing.csv')
    line=table(feed/'lineage.csv')
    check((len(cells),len(events),len(line))==(8,64,32),'Incomplete inventory')
    check(plan['cells']==[list(s) for s in gas_seeds(plan['seed'])],'Missing initial streams')
    near(sum(float(r['photon_eV']) for r in events),info['radiation_eV'])
    near(sum(float(r['heat_eV']) for r in cells),info['thermal_exchange_eV'])
    photons=frames(root,0)
    atoms=frames(root,1)
    check(len(photons)==8 and atoms[0]['n']==0 and atoms[-1]['n']==4,'Incomplete live journal')
    ids=[]
    parents=[]
    for i,cell in enumerate(cells):
        a,b=plan['cells'][i]
        check((int(cell['gas_seed']),int(cell['seed']))==(a,b),'Cell changed')
        gas=Plasma(seed=a)
        for j in range(8):
            gamma=gas.event()
            data=events[8*i+j]
            near(gas.state.time_s,data['time_s'])
            near(gamma.photon_eV,data['photon_eV'])
            near(gamma.wavelength_nm,data['nm'])
            check(gamma.proton+8*i==int(data['proton']) and
                  gamma.electron+8*i==int(data['electron']),'Incorrect emitter')
            if i==0:
                near(photons[j]['energy'],gamma.photon_eV)
                near(photons[j]['x'],gas.state.time_s)
        if i==0:
            with gas.confine(seed=b) as w:
                check(not w.pairs() and w.checkpoint()==base64.b64decode(atoms[0]['cell']),'Prepared bonds')
        intervals=[r for r in history if int(r['cell'])==i]
        check(intervals[-1]['phase']=='stable' and intervals[-1]['pairs']=='4','Unstable cell')
        near(float(intervals[-1]['time_fs'])-float(intervals[-2]['time_fs']),210.)
        near(info['cell_intervals'][i],intervals[-1]['interval'])
        with World.load(feed/f'{i}.axm') as w:
            near(w.stats.time,cell['MD_fs'])
            near(w.stats.heat,cell['heat_eV'])
            if i==0:
                check(w.checkpoint()==base64.b64decode(atoms[-1]['cell']),'Missing final AXM')
            check(len(w.pairs())==4,'Missing molecule')
            for pair in w.pairs():
                for p in (pair.first,pair.second):
                    ids.append(8*i+p)
                    parents.append(8*i+gas.state.occupant[p-1])
    check(set(ids)==set(parents)==set(range(1,65)),'Particle count')
    check(ids==[int(r['proton_'+side]) for r in line for side in ('a','b')],'Bond list changed')
    check(parents==[int(r['captured_electron_'+side]) for r in line for side in ('a','b')],'Event changed')
    near(frames(root,2)[-1]['mean'],info['cluster']['energy_K'])
    joined=plan.get('handoff')=='centres'
    with Cryo.load(source/('joined.axq' if joined else 'random.axq')) as q:
        if joined:
            motion(root,q)
        check(not q.config.fcc and q.config.seed==plan['seed'],'Supplied lattice')
        check(list(q.sample.proton)==ids and list(q.sample.electron)==parents,'Bad bulk transfer')
    return source/'crystal.axq'


def select(root,plan,attempts,path):
    with Cryo.load(path) as q:
        original=q.sample
        check(q.config.seed==plan['seed'],'Initial seed')
    if attempts:
        check(attempts==json.loads((root/'attempts.json').read_text()),'Different decisions')
    elif plan['source']=='checkpoint':
        from hold import hold
        with Cryo.load(path) as restored:
            _,status=hold(restored,21,100,lambda row:None)
            path=root/'checked.axq'
            check(status=='confirmed' and path.read_bytes()==restored.checkpoint(),'Incorrect confirmation')
    for i,attempt in enumerate(attempts,1):
        folder=root/f'round-{i:02d}'
        start=folder/'start.axq'
        if i==1:
            check(start.read_bytes()==path.read_bytes(),'Wrong initial branch')
        else:
            with Cryo.load(path) as q:
                q.bath(60)
                q.step(900)
                check(q.checkpoint()==start.read_bytes(),'Wrong reheat')
        stop=json.loads((folder/'end.json').read_text())['stop']
        check(attempt['round']==i and attempt['stop']==stop and 0<stop<=plan['limit']
              and stop%plan['interval']==0,'Bad stop')
        scan(start.read_bytes(),folder,plan['temperatures_K'],stop,verify_only=True)
        branches=table(folder/'holds.csv')
        options=[(int(r['first_hit']),int(r['temperature_K'])) for r in branches if r['status']=='confirmed']
        if options:
            hit,t=min(options)
            check(i==len(attempts) and (hit,t)==(attempt['first_hit'],attempt['temperature_K']),'Bad selection')
        else:
            check(i<len(attempts) and attempt['temperature_K'] is None,'Missing confirmation')
            t=33
        path=folder/f'{t}K.axq'
    return path,original


def peaks(folder,row,name,q):
    data=[p for p in table(folder/'peaks.csv') if p['sample']==name]
    check(tuple(p['hkl'] for p in data)==FAMILIES and len(row['peaks'])==10,'Missing peak')
    for peak,shown in zip(data,row['peaks']):
        index=peak['hkl']
        waves=directions(index)
        samples=q.scatter(waves)
        near(len(waves)*2,peak['directions'])
        near(2*math.pi*math.hypot(*waves[0])/q.sample.box,peak['q_inv_A'])
        near(min(samples),peak['min_I'])
        near(max(samples),peak['max_I'])
        mean=statistics.mean(samples)
        near(mean,shown[name])
        near(mean,peak['engine_I'])
        near(mean,peak['rattle_I'])
        check(index==shown['hkl'] and 0<=float(peak['max_abs_error'])<1e-10,'Different reflection')


def pressure(root,row,report):
    folder=root/'material'
    with (folder/'release.csv').open() as fp:
        rows=[list(map(float,r)) for r in list(csv.reader(fp))[1:]]
    journal=frames(root,5)
    check(len(rows)==len(journal)==200,'Missing pressure readout')
    for k,(batch,shown) in enumerate(zip(rows,journal),1):
        near(batch[0],shown['T'])
        near(batch[1],shown['beads'])
        near(batch[5],shown['volume'])
        near(k*10,shown['x'])
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/'sample.axv'
        medium(rows,path)
        state=table(path)[0]
    for k,v in state.items():
        near(v,table(folder/'medium.axv')[0][k])
    near(state['molar_cm3'],report['expanded']['molar_cm3'])
    near(state['bulk_modulus_MPa'],report['expanded']['bulk_MPa'])
    speed=math.sqrt(float(state['bulk_modulus_MPa'])*1.e6/report['expanded']['density_kg_m3'])
    near(speed,row['speed'])
    near(speed,report['echo']['compression_speed_m_s'])
    traces=table(folder/'echo-0.101325.csv')
    check(row['traces']==[list(map(float,v)) for v in zip(*(r.values() for r in traces))],'Misaligned echo')
    dt=float(traces[0]['time_us'])
    near(dt,max(.34*1000*DX/speed,min(DT,.61*1000*DX/speed)))
    for i,record in enumerate(traces,1):
        near(i*dt,record['time_us'])
    ranges=[RADIUS+arrival([float(r[k+'_Pa']) for r in traces])*speed*.001*dt/(2*DX) for k in 'ABC']
    near(math.dist(locate(ranges),(125,85))*DX,report['echo']['error_mm'])
    near(row['error'],report['echo']['error_mm'])


def motion_input(root,plan):
    """Check that the reconditioning stage really starts at the saved velocities."""
    from axiom import Motion
    from journal import coords
    check(plan['source']=='checkpoint' and plan['seed']==975,'AXK source')
    target=(32/.0315)**(1/3)
    with Motion.load(root/'input.axk') as m:
        start=m.frame
        change=math.ceil(max(0.,abs(start.box-target)-1.e-10)/.0125)
        rows=frames(root,7)
        check(len(rows)==change+81,'Wrong reconditioning length')
        for index,row in enumerate(rows):
            if index==0:
                stage='saved'
            elif index<=change:
                length=m.frame.box
                stage='compress' if length>target else 'expand'
                m.resize(length+max(-.0125,min(.0125,target-length)))
                m.step(24,.25,21,60)
            elif index<=change+60:
                stage='relax'
                m.step(24,.25,21,60)
            else:
                stage='free'
                m.step(24,.25)
            frame=m.frame
            check(row['pos']==coords(frame.position) and row['stage']==stage,'Wrong motion frame')
            for k,v in dict(x=frame.time,n=frame.steps,box=frame.box,T=frame.temperature,heat=frame.heat,
                            work=frame.work,E=frame.kinetic+frame.potential,closest=frame.closest,
                            drift=frame.balance-start.balance,Q=frame.q6).items():
                near(row[k],v)
        near(frame.box,target)
        near(frame.time-start.time,6*(len(rows)-1))
        check((root/'prepared.axk').read_bytes()==m.checkpoint(),'Motion checkpoint differs')
        with Cryo.load(root/'input.axq') as q:
            check(q.config.beads==16 and q.config.temperature==60 and not q.config.fcc,'Wrong PIMC projection')
            check(list(q.sample.proton)==list(frame.proton) and
                  list(q.sample.electron)==list(frame.electron),'Lost AXK inventory')
            for v,path in zip(frame.position,q.paths()):
                check(all(tuple(v)==tuple(p) for p in path),'Repositioned a molecule')
            with m.project(16,60,plan['seed']) as copy:
                check(copy.checkpoint()==q.checkpoint(),'State after projection')


def audit(root):
    plan=json.loads((root/'plan.json').read_text())
    folder=root/'material'
    report=json.loads((folder/'summary.json').read_text())
    check(plan==report['procedure'],'Changed plan')
    if plan.get('handoff')=='motion':
        motion_input(root,plan)
    path=inventory(root,plan) if plan['source']=='charges' else root/'input.axq'
    path,initial=select(root,plan,report['attempts'],path)
    check(str(path.relative_to(root))==report['selected'] and
          path.read_bytes()==(folder/'crystal.axq').read_bytes(),'Selection does not match')
    end=frames(root,6)
    check(len(end)==1 and end[0]['verified']==report['verified'],'Missing summary')
    row=end[0]
    hot=table(folder/'heating.csv')
    near(statistics.mean(float(r['bragg']) for r in hot),row['hot'])
    near(row['hot'],report['checks']['mean_reheated_bragg'])
    names=['crystal','heated']
    if plan['echo']:
        pressure(root,row,report)
        names.append('expanded')
    if (folder/'after-game.axq').exists():
        names.append('after-game')
    for name in names:
        with Cryo.load(folder/(name+'.axq')) as q:
            s=q.sample
            check(q.config.seed==plan['seed'] and list(s.proton)==list(initial.proton) and
                  list(s.electron)==list(initial.electron),'Particle IDs changed')
            if name==('expanded' if plan['echo'] else 'crystal'):
                for key,value in solid(s).items():
                    check(value==row[key],f'Wrong display value {key}')
            if name=='after-game':
                check(s.temperature==60 and s.bragg<.2,'Game did not heat the sample')
                continue
            if (folder/'peaks.csv').exists():
                peaks(folder,row,name,q)
            if name=='heated':
                near(s.bragg,hot[-1]['bragg'])
                near(s.q6,hot[-1]['q6'])
            else:
                ref=report['checks' if name=='crystal' else 'expanded']
                near(s.bragg,ref['bragg'])
                near(s.q6,ref['q6'])
    print(f"Checked {root.name}, seed {plan['seed']}, {report['selected']}",flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('experiments',type=Path,nargs='+')
    args=parser.parse_args()
    for path in args.experiments:
        if (path/'plan.csv').is_file():
            for record in table(path/'outcomes.csv'):
                trial=path/record['seed']
                if (trial/'material').is_dir():
                    audit(trial)
        else:
            audit(path)
