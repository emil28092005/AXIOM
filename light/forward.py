"""Forward propagation and an event ledger. No inverse design or MD imports."""
from dataclasses import dataclass
from kinematics import (C,D,ME,MP,MH,NUMBERS,ORIGIN,EPS,Four,add,check,norm,number,
                        opal,pair,combine,precise,sub,times,vector,total_bw)

TOL=D('1e-38')


def at_time(point,velocity,t):
    return add(point[1:],times(velocity,t-point[0]))


def meeting(a,p,b,e):
    """Free asymptotic segments. Both must reach the event in the future."""
    u,v=p.speed(),e.speed()
    rel=sub(v,u)
    dim=max(range(3),key=lambda j:abs(rel[j]))
    check(abs(rel[dim])>D('1e-8'),'Cannot resolve encounter')
    t0=max(a[0],b[0])
    delta=sub(at_time(a,u,t0),at_time(b,v,t0))
    t=t0+delta[dim]/rel[dim]
    check(t>t0,'Backward meeting')
    left=at_time(a,u,t)
    miss=norm(sub(left,at_time(b,v,t)))
    check(miss<TOL,'Free paths miss the proposed encounter')
    return (t,*left),miss


def numbers(kinds):
    return tuple(map(sum,zip(*(NUMBERS[a] for a in kinds))))


def vertex(name,at,inkinds,inputs,kinds,outputs,direction,details):
    charge=numbers(inkinds)
    check(charge==numbers(kinds),'Charge, baryon or lepton number changed')
    imbalance=inputs[0]+inputs[1]-outputs[0]-outputs[1]
    check(imbalance.error()<EPS,'Momentum or energy changed at a vertex')
    return dict(event=name,at=at,inputs=inkinds,outputs=kinds,
                incoming=[a.flat() for a in inputs],outgoing=[a.flat() for a in outputs],
                direction=direction,quantum_numbers=charge,delta=imbalance.flat(),**details)


def convert(spec,kind):
    a=Four.read(spec['g1'],0)
    b=Four.read(spec['g2'],0)
    place=tuple(map(number,spec['at']))
    check(len(place)==4,'Missing production event')
    mu=number(spec['cosine'])
    phi=tuple(map(number,spec['azimuth']))
    mass=MP if kind=='p' else ME
    w=(a+b).mass()
    first,second,axis=pair(a,b,mass,mu,phi)
    details=dict(w_eV=w,cosine=mu,azimuth=phi)
    if kind=='p':
        band,(value,stat,syst),weights=opal(w)
        check(abs(mu)<D('.6'),'Outside OPAL angular range')
        details.update(opal_bin=band,sigma_nb=value,stat_nb=stat,syst_nb=syst)
        kinds=['p','pbar']
    else:
        details.update(sigma_m2=total_bw(w))
        kinds=['e-','e+']
    event=vertex(kind,place,['g','g'],(a,b),kinds,(first,second),axis,details)
    return [first,second],event


def react(cell,frame,coast):
    p,pe=convert(cell['proton'],'p')
    e,ee=convert(cell['electron'],'e-')
    events=[pe,ee]
    final=[]
    launch=[]
    for j in range(2):
        where,miss=meeting(pe['at'],p[j],ee['at'],e[j])
        axis=vector(cell['anti_axis' if j else 'photon_axis'])
        atom,photon,t=combine(p[j],e[j],axis)
        rest=frame if j else frame.flip()
        # All captures in each branch are simultaneous with the same z.
        # No time-dilation approximation is used for transverse motion.
        local=atom.boost(rest)
        local.verify(MH)
        velocity=local.speed()
        check(max(abs(velocity[1]),abs(velocity[2]))<TOL,'Non-collinear atomic output')
        x=where[1]+velocity[0]*coast
        name='Hbar' if j else 'H'
        cm_light=photon.boost((p[j]+e[j]).flip())
        detail=dict(relative_eV=t,photon_cm_eV=cm_light.E,photon_lab_eV=photon.E,
                    miss_A=miss,local4=local.flat(),x_A=x,v_A_fs=velocity[0])
        events.append(vertex(name,where,['pbar','e+'] if j else ['p','e-'],(p[j],e[j]),
                             [name,'g'],(atom,photon),axis,detail))
        final.extend([atom,photon])
        launch.append((x,velocity[0]))
    return events,final,launch


@dataclass(frozen=True)
class Result:
    events:list
    positions:tuple
    velocities:tuple
    anti_positions:tuple
    anti_velocities:tuple
    report:dict

    def initial(self,mass):
        check(len(self.positions)==3,'Use three atoms for the molecular simulation')
        # Remove only sub-roundoff zero components before switching from
        # 72 decimal digits to IEEE binary64.
        values=[0. if abs(x)<TOL else float(x) for x in self.positions+self.velocities]
        return (mass,mass,mass,*values)


def tally(initial,final):
    e=Four(D(0),ORIGIN)
    f=Four(D(0),ORIGIN)
    for p in initial:e=e+p
    for p in final:f=f+p
    check((e-f).error()<TOL,'Full ledger does not balance')
    return dict(photons_in=len(initial),atoms=len(final)//4,anti_atoms=len(final)//4,
                photons_out=len(final)//2,incoming=e.flat(),outgoing=f.flat(),
                mass_energy_eV=len(final)//2*MH,delta=(e-f).flat(),peak=(e-f).error())


@precise
def propagate(spec):
    check(spec['format']=='AXLI-1' and 1<=len(spec['cells'])<=192,'Invalid experiment')
    frame=Four.read(spec['matter_frame'],1)
    check(abs(frame.p[0])+abs(frame.p[1])<EPS and frame.p[2]>0,'Expected a longitudinal frame')
    coast=number(spec['coast_fs'])
    check(0<=coast<=2000,'Invalid coast time')
    events=[]
    final=[]
    initial=[]
    states=[]
    for i,cell in enumerate(spec['cells']):
        batch,out,launch=react(cell,frame,coast)
        for q in batch:q['index']=i+1
        for q in batch[:2]:initial.extend(Four.read(a,0) for a in q['incoming'])
        for j in (2,3):
            here=batch[j]['at']
            if i:
                first=events[j]['at']
                check(max(abs(first[k]-here[k]) for k in (0,2,3))<TOL,'Unsynchronised assembly')
        events.extend(batch)
        final.extend(out)
        states.append(launch)
    report=tally(initial,final)
    report.update(gamma=frame.E,coast_fs=coast,max_miss_A=max(a.get('miss_A',0) for a in events),
                  vertex_error=max(abs(t) for a in events for t in a['delta']),
                  capture_eV=sum(a.get('photon_lab_eV',0) for a in events))
    x,vel=zip(*(pair[0] for pair in states))
    xa,va=zip(*(pair[1] for pair in states))
    return Result(events,x,vel,xa,va,report)
