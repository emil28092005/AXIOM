"""Audit the recorded complex wave function with NumPy and SciPy on CPU.

Independent direct sinc DVR for the isolated molecule, tensor interpolation
from the electronic CSV, natural-order FFTs and projection in Jacobi coordinates.
No Vulkan or AXIOM shared library is loaded.
"""
from argparse import ArgumentParser
import csv
from math import fsum,pi
from pathlib import Path
import numpy as np
from scipy.linalg import eigh
from reader import Wave,need
from campaign import BASES,CASES,PROJECT

HBAR=.6582119569509067
MASS=103.64269652680505*1.00782503223
ALPHA=HBAR**2/MASS


def reference_potential(file,x,wall):
    with file.open() as stream:
        r=list(csv.DictReader(stream))[1:]
    knots=np.array([float(d['left_A']) for d in r if d['j']=='-1'])
    n=len(knots)
    table=np.full((n,n),np.nan)
    pair=np.full(n,np.nan)
    for d in r:
        i,j=int(d['i']),int(d['j'])
        if j==-1:pair[i]=float(d['V_eV'])
        else:table[i,j]=table[j,i]=float(d['V_eV'])
    need(np.all(np.isfinite(table)) and len(pair)==97,'Incomplete potential')
    # Obtain first two derivatives at the nodes via local polynomial fits.
    D=np.zeros((n,3,n))
    for j in range(n):
        pos=min(max(j-3,0),n-7)
        z=knots[pos:pos+7]/knots[j]-1
        fit=np.linalg.inv(np.vander(z,7,increasing=True))
        D[j,:,pos:pos+7]=fit[:3]*np.array([1.,1./knots[j],2./knots[j]**2])[:,None]
    # Polynomial in t=(r-r_i)/h fixed by six constraints at t=0 and t=1.
    endpoint=np.array([[1,0,0,0,0,0],[0,1,0,0,0,0],[0,0,2,0,0,0],
                       [1,1,1,1,1,1],[0,1,2,3,4,5],[0,0,2,6,12,20]],float)
    inverse=np.linalg.inv(endpoint)
    sample=np.clip(x,knots[0],6.5)
    idx=np.searchsorted(knots,sample,side='right')-1
    h=knots[idx+1]-knots[idx]
    t=(sample-knots[idx])/h
    reduced=np.vander(t,6,increasing=True)@inverse
    reduced*=h[:,None]**np.array([0,1,2,0,1,2])
    weights=np.einsum('ij,ijk->ik',reduced,np.concatenate((D[idx],D[idx+1]),axis=1))
    u=weights@pair
    z=np.clip(x-5.5,0.,1.)
    taper=1.-z**3*(10.-15.*z+6.*z*z)
    scaled=weights*taper[:,None]
    a=u*taper
    v=scaled@table@scaled.T+np.outer(a,1.-taper)+np.outer(1.-taper,a)
    grad=scaled@table@D[0,1]+(1.-taper)*(D[0,1]@pair)
    q=np.maximum(0.,.25-x)
    inc=np.minimum(95.,-np.outer(q,grad)+70.*wall*(q[:,None]/.25)**2)
    a+=np.minimum(95.,-q*(D[0,1]@pair)+70.*wall*(q/.25)**2)
    return a,v+inc+inc.T


def sinc_modes(pair,x,h,rmax=6.5):
    # A matrix for the continuous, non-periodic second derivative on sinc
    # functions, restricted to sampled positions inside the two hard walls.
    m=int((rmax-x[0])/h)
    j=np.arange(1,m)
    d=np.subtract.outer(j,j)
    diag=(d==0)
    T=ALPHA/h**2*np.where(diag,pi**2/3.,2.*(-1.)**d/np.maximum(1,d*d))
    e,v=eigh(T+np.diag(pair[j]),subset_by_value=(-6.,0.))
    return e,v.T,x[j]


def project(field,r,x,k,modes,gate):
    part=field[1:len(r)+1]
    # Continuous y -> y + r/2 shift.
    psi=np.fft.ifft(np.fft.fft(part,axis=1)*np.exp(-.5j*np.outer(r,k)),axis=1)
    amps=modes@psi
    # Replicate a grid point window using the exact same endpoint convention.
    first=int(np.ceil((gate-x[0])/(x[1]-x[0])))
    last=int(np.floor((x[-1]-.5-x[0])/(x[1]-x[0])+1))
    bins=(np.arange(len(x))>=first)&(np.arange(len(x))<last)
    return np.sum(abs(amps[:,bins])**2,axis=1)


def inspect(folder,basis):
    w=Wave(folder)
    need(w.matches(PROJECT/'triad/data'/(basis+'.bin')),'Wrong electronic basis')
    n=w.n
    h=w.L/w.n
    x=np.arange(n)*h+w.origin
    k=2.*pi*np.fft.fftfreq(n,h)
    f=np.frombuffer(w.final_field(),dtype='<c16').reshape(n,n)
    density=abs(f)**2
    norm=density.sum()
    pair,potential=reference_potential(PROJECT/'triad/data'/(basis+'.csv'),x,w.wall)
    u=np.sum(density*potential)
    sq=k*k
    k[n//2]=0.
    kinetic=ALPHA*(sq[:,None]+sq[None,:]-np.outer(k,k))
    K=np.sum(np.abs(np.fft.fft2(f,norm='ortho'))**2*kinetic)
    k=2.*pi*np.fft.fftfreq(n,h)
    e,modes,r=sinc_modes(pair,x,h)
    left=project(f.T,r,x,k,modes,10.)
    right=project(f,r,x,k,modes,10.)
    need(len(e)==len(w.energies),'Different count of bound states')
    z=w.frame(w.count-1)
    with (folder/'integrity.csv').open() as stream:
        row=list(csv.DictReader(stream))[-1]
    dE=max(abs(e-w.energies))
    dP=max(np.max(abs(left-z.left)),np.max(abs(right-z.right)))
    coarse=density.reshape(256,n//256,256,n//256).sum(axis=(1,3))
    packed=np.clip(np.rint(255.+14.*np.log(np.maximum(1.e-30,coarse))),0,255)
    dimg=int(np.max(np.abs(packed-np.frombuffer(z.image,np.uint8).reshape(256,256))))
    return dict(basis=basis,case=folder.name,N=n,E_eV=K+u,
                norm_error=abs(norm-1.),dK_eV=abs(float(row['K_eV'])-K),
                dU_eV=abs(float(row['U_eV'])-u),P12=fsum(left),P23=fsum(right),
                d_level_eV=dE,d_population=dP,d_image=dimg)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('--basis',choices=BASES,nargs='+',default=list(BASES))
    parser.add_argument('--cases',choices=CASES,nargs='+',default=['primary','half'])
    parser.add_argument('--out',type=Path)
    a=parser.parse_args()
    rows=[]
    for basis in a.basis:
        for case in a.cases:
            d=inspect(a.folder/basis/case,basis)
            print(d,flush=True)
            rows.append(d)
            need(max(d['dK_eV'],d['dU_eV'],d['norm_error'])<1.e-9 and
                 d['d_level_eV']<1.e-5 and d['d_population']<1.e-5 and d['d_image']<=1,
                 'Independent projection check failed')
    if a.out:
        with a.out.open('w',newline='') as f:
            writer=csv.DictWriter(f,fieldnames=rows[0].keys(),lineterminator='\n')
            writer.writeheader()
            writer.writerows(rows)
