"""Prepare a kinematically matched, explicitly conditional photon experiment.

This part runs inverse kinematics. The separate forward solver receives no
target atoms, no charged particle momenta and no desired chemical outcome.
"""
from kinematics import (BIND, C, D, ME, MH, MP, ONE, X, Z, Four, Random, add,
    azimuth, check, cone, dot, electron_angle, momentum, number, phase, precise,
    proton_angle, separate, times, unit)


def incoming(rng,p,mass,place):
    """Paired back-to-back photons in their own CM frame (here the lab)."""
    w=2*p.E
    check(w>2*mass,'Pair threshold')
    mu=proton_angle(rng,w) if mass==MP else electron_angle(rng,w)
    observed=unit(p.p)
    axis=cone(observed,mu,azimuth(rng))
    incoming=Four(p.E,times(axis,p.E))
    return dict(at=place,g1=incoming.flat(),g2=incoming.flip().flat(),
                cosine=mu,azimuth=phase(axis,observed))


@precise
def design(positions,speeds,seed=31,proton_gev='2.2',relative='.30',drift_fs=100):
    """Given an atomic entrance channel, derive the required initial photons.

    Positions in angstrom and speeds in angstrom/fs at the chemistry interface.
    Each PE ionization energy is defined in its own pair CM, not in the lab.
    """
    check(1<=seed<2**53,'Seed outside range')
    rng=Random(seed)
    scale=number(proton_gev)
    check(D('2.16')<=scale<=D('2.94'),'No OPAL data for the requested group')
    gamma=scale*D('1e9')/(2*MP)
    beta=(1-1/gamma**2).sqrt()
    frame=Four(gamma,times(Z,gamma*beta))
    drift=number(drift_fs)
    check(0<=drift<=2000,'Invalid coast time')
    t=number(relative)
    check(D('.01')<=t<=20,'Relative energy outside preparation range')
    target_mass=MP+ME+t
    # Length of the free-flight segments is an external convention here.
    distance=D('1e5')
    cells=[]
    for i,(x,v) in enumerate(zip(positions,speeds,strict=True)):
        x=number(x)
        v=number(v)
        atom=momentum(MH,times(X,v)).boost(frame)
        light=times(X,-1 if i%2 else 1)
        k=((target_mass-MH)*(target_mass+MH))/(2*(atom.E-dot(atom.p,light)))
        total=atom+Four(k,times(light,k))
        d=unit(total.p)
        p,e=separate(total,d)
        # Choose the two creation times by propagating back from one
        # meeting point. Opposite momenta cause an antiparticle meeting.
        origin=x-v*drift-distance*d[0]/d[2]
        def launch(body):
            return (-distance/body.speed()[2],origin,D(0),D(0))
        cells.append(dict(proton=incoming(rng,p,MP,launch(p)),electron=incoming(rng,e,ME,launch(e)),
                          photon_axis=light,anti_axis=times(light,-1)))
    return dict(format='AXLI-1',matter_frame=frame.flat(),coast_fs=drift,cells=cells)
