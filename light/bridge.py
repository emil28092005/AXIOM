"""Pass actual photon outputs to the three-nucleus calculation."""
from decimal import Decimal as D
import json
import math
from pathlib import Path
import sys

from forward import propagate,TOL
from kinematics import (BIND,C,EPS,Four,MH,MP,ME,ORIGIN,X,add,check,number,precise,
                         times)

BASE=Path(__file__).resolve().parent
if str(BASE.parent/'triad') not in sys.path:sys.path.insert(0,str(BASE.parent/'triad'))
from triad import AMU,H,Shot


def normalize(obj):
    return json.loads(json.dumps(obj,default=str,allow_nan=False,sort_keys=True))


def prepare_shot(shot,seed=31,proton_gev='2.2',relative='.30',coast=100):
    from prepare import design
    check(shot.atoms=='HHH','This source produces three hydrogen atoms')
    a=shot.initial()
    # These are entrance conditions. Whether any two H atoms actually
    # bind is decided only after the forward experiment.
    return normalize(design(list(map(str,a[3:6])),list(map(str,a[6:9])),seed,
                            proton_gev,relative,coast))


@precise
def incoming(spec):
    check(isinstance(spec,dict) and len(spec.get('cells',()))==3,'Three photon cells required')
    q=propagate(spec)
    a=q.initial(H)
    velocity=a[6]
    check(velocity>0 and a[7]==a[4]==0. and a[8]==-velocity and a[3]<0.<a[5],
          'Use symmetric inward speeds and a stationary central atom')
    check(all(q.anti_positions[j+1]-q.anti_positions[j]>D('6.5') and
              q.anti_velocities[j+1]>q.anti_velocities[j] for j in range(2)),
          'The antihydrogen branch must be receding outside the interaction region')
    # Reconstruct the familiar control labels from the actual delivered state.
    # Do not replace the state to be integrated with rounded control values.
    shot=Shot(round(.5*AMU*H*velocity**2,12),round((a[3]+a[5])/velocity,12),
              'HHH',round(min(-a[3],a[5]),12))
    check(max(abs(x-y) for x,y in zip(shot.initial(),a,strict=True))<1.e-12,
          'Incompatible three-atom preparation')
    events=[]
    for e in q.events:
        if e['event']!='H':continue
        k=e['photon_cm_eV']
        t=e['relative_eV']
        events.append(dict(proton=e['index'],electron=e['index'],seconds=0.,
            photon_eV=float(k),photon_lab_eV=float(e['photon_lab_eV']),
            kinetic_eV=float(t),wavelength_nm=float(D('1239.8419843320026')/k),
            recoil_eV=float(t+BIND-k)))
    return q,shot,a,events


def check_photons(meta,rows):
    q,shot,a,events=incoming(meta['photons'])
    check(meta['atoms']=='HHH' and (shot.energy,shot.delay,shot.distance)==
          (meta['energy'],meta['delay'],meta['distance']) and events==meta['captures'],
          'Optical source and capture labels differ')
    if meta['direction']==1:
        check(tuple(a)==rows[0][:9],'Nuclear state was not propagated from input photons')
    return q


def realize(spec,surface,fs=100,per_fs=200,seed=31,engine='rattle'):
    from motion import Motion
    spec=normalize(spec)
    q,shot,start,events=incoming(spec)
    record=Motion.create(shot,surface,fs,per_fs,seed,engine,start,1,events,spec)
    return q,record


def final_pair(w,internal,direction):
    """Relativistic two-product bookkeeping *after* the classical decision.

    Treat the continuously valued classical pair energy as a rest-energy
    contribution. This does not quantize vibrational levels.
    """
    a=2*MH+internal
    b=MH
    check(w>a+b and 0<a<2*MH,'Invalid bound branch')
    k=((w-a-b)*(w+a+b)*(w-a+b)*(w+a-b)).sqrt()/(2*w)
    p=times(X,k*direction)
    return Four((a*a+k*k).sqrt(),p),Four((b*b+k*k).sqrt(),times(p,-1))


@precise
def ledger(q,record):
    check(record.meta['direction']==1,'Use the forward experiment for energy accounting')
    result=record.meta['result']
    local=Four(D(0),ORIGIN)
    other=Four(D(0),ORIGIN)
    for e in q.events:
        if e['event']=='H':
            local=local+Four.read(e['local4'],MH)
            other=other+Four.read(e['outgoing'][1],0)
        if e['event']=='Hbar':
            other=other+Four.read(e['outgoing'][0],MH)+Four.read(e['outgoing'][1],0)
    check(max(map(abs,local.p))<TOL,'Non-zero atomic source momentum')
    k=local.E-3*MH
    start=record.rows[0]
    last=record.rows[-1]
    classical_in=D.from_float(start[12])+D.from_float(start[11])
    classical_out=D.from_float(last[12])+D.from_float(last[11])
    info=dict(q.report)
    info.update(local_kinetic_eV=k,classical_in_eV=classical_in,
                transfer_delta_eV=classical_in-k,classical_drift_eV=classical_out-classical_in,
                end_offset_eV=classical_out-k,
                effective_mass_offset_eV=D(str(AMU))*D(str(H))*C*C-MH,
                matter_x_A=q.positions,matter_v_A_fs=q.velocities,
                anti_x_A=q.anti_positions,anti_v_A_fs=q.anti_velocities)
    # Keep the mismatch between atomic and chemistry models visible, even
    # when an on-shell four-vector for the products is requested.
    if result['outcome'] in ('12','23'):
        sign=-1 if result['outcome']=='12' else 1
        atom=2 if sign<0 else 0
        check(last[6+atom]*sign<0,'The lone atom must be receding')
        internal=D.from_float(result['internal_eV'])
        molecule,single=final_pair(local.E,internal,sign)
        gamma=info['gamma']
        frame=Four(gamma,(D(0),D(0),(gamma**2-1).sqrt()))
        mol_lab=molecule.boost(frame)
        atom_lab=single.boost(frame)
        check(molecule.verify(2*MH+internal) and single.verify(MH),'Exit mass shell')
        final=other+mol_lab+atom_lab
        incoming4=Four(info['incoming'][0],tuple(info['incoming'][1:]))
        offset=final-incoming4
        check(offset.error()<TOL,'Two-channel momentum sum')
        info['kinematic_matching']=dict(H2_lab=mol_lab.flat(),H_lab=atom_lab.flat(),
            final=final.flat(),residual_eV=offset.flat(),
            single_speed_change_A_fs=single.speed()[0]-D.from_float(last[6+atom]),
            continuous_internal_eV=internal)
    return info
