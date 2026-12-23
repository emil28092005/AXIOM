"""Cross-check the molecular handoff, energy accounting and classical control."""
from contextlib import ExitStack
from pathlib import Path
import math
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from axiom import World, Material, Layout, defaults, Body, Vec, AxiomError, Motion, Cryo, Plasma


def check(ok,why):
    if not ok:
        raise ValueError(why)


def fails(f):
    try:
        f()
    except (AxiomError,ValueError):
        return
    raise ValueError('Accepted invalid operation')


def near(a,b,tol=1.e-10):
    if not math.isclose(a,b,abs_tol=tol,rel_tol=tol):
        raise ValueError(f'{a} and {b} disagree')


def delta(a,b):
    return [x-y for x,y in zip(a,b)]


def force(frame):
    for axis in zip(*frame.force):
        near(sum(axis),0)


def fixture(stack):
    # Four separated pairs, for an algebraic centre-of-mass test only.
    inputs=[]
    inventory=[]
    for i in range(8):
        cloud=stack.enter_context(World(defaults(Material.HYDROGEN,Layout.EMPTY,0,box=6.4)))
        gas=Plasma(seed=153+i)
        while gas.state.atoms<8:
            gas.event()
        sites=[]
        for j in range(4):
            p,q=2*(j%2)-1,2*(j//2)-1
            for sign in (-1,1):
                sites.append(Body(Vec(p*1.50+.3707*sign,q*1.55,p*q*1.50),
                                  Vec(.002*sign+.0001*i,-q*.001,-p*.001)))
        cloud.replace(sites)
        check(len(cloud.pairs())==4,'Bad fixture')
        inputs.append(cloud)
        inventory.append(gas)
    return inputs,inventory


with ExitStack() as stack:
    cells,inventory=fixture(stack)
    fails(lambda: Motion([cells[0]]*8))
    fails(lambda: Motion(cells,[Plasma()]*8))
    fails(lambda: Motion(cells[:4]))
    fails(lambda: Motion(cells,gap=math.inf))
    original=[w.checkpoint() for w in cells]
    with Motion(cells,inventory) as m:
        start=m.frame
        for i,w in enumerate(cells):
            offset=[(1 if i & (1<<k) else -1)*start.box/4 for k in range(3)]
            by_id={s.id:s for s in w.bodies()}
            for j,pair in enumerate(w.pairs()):
                n=4*i+j
                ids=[pair.first,pair.second]
                for h,idx in enumerate(ids):
                    check(start.proton[2*n+h]==i*8+idx,'Wrong hydrogen centre')
                    check(start.electron[2*n+h]==i*8+inventory[i].state.occupant[idx-1],'Wrong gas event')
                for k,axis in enumerate(zip(*(by_id[idx].position for idx in ids))):
                    near(tuple(start.position[n])[k],offset[k]+sum(axis)/2)
                for k,axis in enumerate(zip(*(by_id[idx].velocity for idx in ids))):
                    near(tuple(start.velocity[n])[k],sum(axis)/2)
        force(start)
        for bad in [lambda:m.step(0),lambda:m.step(2,.7),lambda:m.step(1,.1,6,.01),
                    lambda:m.resize(math.nan),lambda:m.resize(8),lambda:m.kick(0,(0,0,0)),
                    lambda:m.kick(1,(.5,0,0)),lambda:m.project()]:
            fails(bad)
            check(bytes(start)==bytes(m.frame),'Rejected operation changed the cloud')
        m.step(200,.2,60,30)
        heat=m.frame
        check(abs(heat.heat)>1e-4 and heat.work==0,'Bath is inactive')
        near(heat.balance,start.balance,1.e-5)
        near(math.dist(start.momentum,heat.momentum),0)
        m.resize(16.0)
        resized=m.frame
        near(resized.balance,heat.balance)
        near(resized.work,resized.potential-heat.potential)
        m.kick(7,(.001,.002,-.004))
        impulse=m.frame
        near(impulse.balance,resized.balance)
        near(impulse.work-resized.work,impulse.kinetic-resized.kinetic)
        near(math.dist(delta(impulse.momentum,resized.momentum),
                       [2*cells[0].config.mass*v for v in (.001,.002,-.004)]),0)
        point=m.checkpoint()
        check(len(point)==2100,'Unexpected motion record size')
        fails(lambda:Motion.from_checkpoint(point[:-1]))
        fails(lambda:Motion.from_checkpoint(point+b'0'))
        scrambled=bytearray(point)
        scrambled[1560]^=1
        fails(lambda:Motion.from_checkpoint(scrambled))
        with Motion.from_checkpoint(point) as branch:
            check(branch.checkpoint()==point and bytes(branch.frame)==bytes(m.frame),'Restore differs')
            m.step(200,dt=.1)
            branch.step(200,dt=.1)
            check(branch.checkpoint()==m.checkpoint(),'Restored trajectory changed')
        near(m.frame.balance,impulse.balance,1e-5)
        near(m.frame.heat,impulse.heat)
    check(original==[w.checkpoint() for w in cells],'Joining consumed a source checkpoint')

with Cryo(21,16,.028,912,True) as sample:
    before=sample.checkpoint()
    with Motion.launch(sample,25,1147) as m,Motion.launch(sample,25,1147) as n:
        a=m.frame
        near(a.temperature,25)
        near(math.hypot(*a.momentum),0)
        near(a.q6,sample.sample.q6)
        with m.project(16,21,912) as copied:
            near(copied.sample.potential_K,sample.sample.potential_K)
        # Compare different batching, convergence at a common final time,
        # time reversal and every initial path slice.
        def drift(dt):
            with Motion.launch(sample,25,1147) as trial:
                trial.step(round(20/dt),dt)
                return abs(trial.frame.balance-a.balance)
        coarse,fine=drift(.25),drift(.125)
        check(fine<coarse*.45 and fine<2e-6,f'Verlet convergence {coarse}/{fine}')
        m.step(400,.25)
        n.step(234,.25)
        n.step(166,.25)
        check(bytes(m.frame)==bytes(n.frame),'Batch dependence')
        b=m.frame
        force(b)
        near(math.dist(b.momentum,a.momentum),0)
        with m.project(32,60) as q:
            near(q.sample.potential_K*32*8.617333262145e-5,b.potential)
            for x,path in zip(b.position,q.paths()):
                check(all(tuple(p)==tuple(x) for p in path),'Coordinate change during projection')
            q.step(5)
            check(q.sample.sweeps==5,'Projected paths do not evolve')
        for i,v in enumerate(b.velocity):
            m.kick(i+1,[-2*x for x in v])
        m.step(400,.25)
        back=m.frame
        for i,x in enumerate(a.position):
            near(math.dist(x,back.position[i]),0,1e-9)
            near(math.dist(a.velocity[i],[-v for v in back.velocity[i]]),0,1e-9)
    check(before==sample.checkpoint(),'Launching changed the source')
print('Labels and COM, controls, thermal exchange, projection and reversibility passed')
print(f'20 fs absolute energy drift at dt .25 and .125 fs: {coarse} and {fine} eV')
