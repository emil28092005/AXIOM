"""Independent tree-level matrix-element and sampling checks. Requires NumPy."""
from argparse import ArgumentParser
import json
import math
from pathlib import Path
from random import Random

import numpy as np
import kinematics as source


def block(a,b,c,d):
    return np.block([[a,b],[c,d]]).astype(np.complex128)


i=np.eye(2)
z=np.zeros((2,2))
pauli=[np.array(s) for s in ([[0,1],[1,0]],[[0,-1j],[1j,0]],[[1,0],[0,-1]])]
t=block(i,z,z,-i)
x,y,k=[block(z,a,-a,z) for a in pauli]
one=np.eye(4)


def trace(w,mu,phi):
    """Trace over final spins and average over two linear polarizations each.

    Work in units m_e = c = 1. k1 and k2 point along the opposite z axes.
    The initial photons are distinguishable by direction. No symmetry
    divisor for the two different charges in the final state.
    """
    a=w/2
    p=math.sqrt((a-1)*(a+1))
    b=p/a
    along=p*mu
    transverse=p*math.sqrt(1-mu*mu)
    momentum=k*along+transverse*(x*math.cos(phi)+y*math.sin(phi))
    p1=a*t-momentum
    p2=a*t+momentum
    d1=(p1-a*(t-k)+one)/(-2*a*(a-along))
    d2=(p1-a*(t+k)+one)/(-2*a*(a+along))
    density=0.
    for e in (x,y):
        for f in (x,y):
            diagrams=e@d1@f+f@d2@e
            adj=t@diagrams.conjugate().T@t
            spin=np.trace((p1+one)@diagrams@(p2-one)@adj)
            assert abs(spin.imag)<2.e-9 and spin.real>=-1.e-10
            density+=spin.real/4
    # d sigma/d cos = beta |M|^2 / (32 pi s), e^2 = 4 pi alpha
    return math.pi*.5*float(source.RE)**2*b*density/w**2


def integral(energy,a,b,n):
    xs,weights=np.polynomial.legendre.leggauss(n)
    centre,scale=(b+a)/2,(b-a)/2
    return scale*math.fsum(u*float(source.differential_bw(energy,source.D(str(centre+scale*x))))
                           for x,u in zip(xs,weights))


def counts(draw,bins,rng,w,proton=False):
    hist=[0]*bins
    for _ in range(draw):
        if proton:
            x=source.proton_angle(rng,w)
            j=int(10*abs(x))
        else:
            x=source.electron_angle(rng,w)
            j=int((x+1)*bins/2)
        assert abs(x)<1
        hist[j]+=1
    return hist


def compare(hist,expected):
    n=sum(hist)
    norm=math.fsum(expected)
    pred=[v*n/norm for v in expected]
    # Fixed deterministic seed. Broad regression bound, not a fit.
    stat=math.fsum((a-b)**2/b for a,b in zip(hist,pred,strict=True))
    assert stat<65
    return dict(observed=hist,expected=pred,chi_square=stat,df=len(hist)-1)


def run(samples):
    rng=Random(5001)
    rows=[]
    for w in (2.0001,2.05,2.35,3.,5.,12.,40.):
        energy=source.ME*source.D(str(w))
        err=0.
        values=0
        for mu in (-1.,-.999,-.82,-.5,0.,.05,.61,.95,.999,1.):
            ds=float(source.differential_bw(energy,source.D(str(mu))))
            for angle in (0.,.733,1.57):
                err=max(err,abs(trace(w,mu,angle)/ds-1))
                values+=1
        total=float(source.total_bw(energy))
        # Split near forward / backward peaks.
        integ=sum(integral(energy,a,b,72) for a,b in
                  ((-1,-.98),(-.98,-.5),(-.5,.5),(.5,.98),(.98,1)))
        assert err<1.e-10 and abs(integ/total-1)<1.e-10
        rows.append(dict(W_me=w,W_eV=float(energy),trace_count=values,max_differential_relative=err,
                         analytic_m2=total,quadrature_m2=integ,integral_relative=abs(integ/total-1)))
    stats={}
    for ratio in ('2.35','6','20'):
        energy=source.D(ratio)*source.ME
        prediction=[integral(energy,j/10-1,(j+1)/10-1,56) for j in range(20)]
        stats['e_'+ratio]=compare(counts(samples,20,rng,energy),prediction)
    for gev in ('2.2','2.85'):
        energy=source.D(gev)*source.D('1e9')
        weights=list(map(float,source.opal(energy)[2]))
        stats['p_'+gev]=compare(counts(samples,6,rng,energy,True),weights)
    return dict(trace=rows,draws_per_band=samples,angles=stats)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('--samples',type=int,default=50000)
    parser.add_argument('--out',type=Path)
    args=parser.parse_args()
    answer=run(args.samples)
    if args.out:args.out.write_text(json.dumps(answer,indent=2)+'\n')
    print('Maximum relative errors, differential and total',
          max(r['max_differential_relative'] for r in answer['trace']),
          max(r['integral_relative'] for r in answer['trace']))
    for area,q in answer['angles'].items():print(area,q['chi_square'],q['df'])
