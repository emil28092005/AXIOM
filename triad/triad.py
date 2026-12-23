"""AXIOM. Recombination on an electronic H3 surface. No preset bonds."""
from dataclasses import dataclass
import ctypes as C
from functools import lru_cache
from math import fsum, isfinite, sqrt
from pathlib import Path
import os
import struct
import subprocess
import sys
import zlib

from table import BASES, HERE, RECORDS, check

PROJECT=HERE.parent
BIN=PROJECT/'bin'
H=1.00782503223
AMU=103.64269652680505
CUT=6.5
HMIN=.25
MASS={'H':H,'D':2.01410177812}
ROW=struct.Struct('<20d')
Plane=C.c_double*RECORDS
Slice=C.c_double*20


def first(paths):
    return next((p for p in paths if p.is_file()),paths[0])


@lru_cache(maxsize=1)
def library():
    lib=C.CDLL(os.environ.get('AXIOM_TRIAD_LIBRARY') or first(
        [BIN/'libaxiom_triad.so',PROJECT/'lib/libaxiom_triad.so']))
    lib.axtr_run.argtypes=[C.POINTER(Plane),C.POINTER(Slice),C.c_size_t,C.POINTER(Slice)]
    lib.axtr_valid.argtypes=[C.POINTER(Plane)]
    lib.axtr_run.restype=C.c_int
    lib.axtr_valid.restype=C.c_int
    return lib


@dataclass(frozen=True)
class Shot:
    energy:float=.50
    delay:float=0.
    atoms:str='HHH'
    distance:float=7.

    def initial(self):
        check(.025<=self.energy<=2.5 and -160<=self.delay<=160 and 6.5<=self.distance<=40.
              and len(self.atoms) in (2,3) and all(c in MASS for c in self.atoms),
              'Use 2 or 3 atoms H or D, 0.025..2.5 eV, -160..160 fs and 6.5..40 A')
        mass=[MASS[c] for c in self.atoms]
        if len(mass)==2:mass.append(0.)
        u=sqrt(2*self.energy/(AMU*mass[0]))
        v=sqrt(2*self.energy/(AMU*mass[2])) if mass[2] else 0.
        # delay is the difference of free arrival times at the middle atom.
        t=max(self.distance/u,self.distance/v if mass[2] else 0.)
        left=u*(t+max(-self.delay,0.))
        right=v*(t+max(self.delay,0.))
        return (*mass,-max(left,self.distance),0.,max(right,self.distance),u,0.,-v)

    def nominal(self):
        r=self.initial()
        return min(-r[3]/r[6],-r[5]/r[8]) if r[2] else -r[3]/r[6]


def native_state(initial,dt,advance,repeat):
    check(len(initial)>=9 and all(isfinite(x) for x in initial[:9]),'Invalid native state')
    check(abs(dt)<=.1 and isinstance(advance,int) and 0<=advance<=1000000 and
          isinstance(repeat,int) and 1<=repeat<=100000,'Invalid step block')
    return (*initial[:9],dt,advance,*([0.]*8),repeat)


class Surface:
    def __init__(self,basis='cc-pvtz',directory=HERE/'data'):
        check(basis in BASES,'Unknown electronic basis')
        self.basis=basis
        self.raw=(directory/(basis+'.bin')).read_bytes()
        check(len(self.raw)==8*RECORDS,'Missing spline data')
        self.crc=zlib.crc32(self.raw)
        self.grid=Plane.from_buffer_copy(self.raw)

    def last(self,initial,dt,n):
        s=Slice(*native_state(initial,dt,n,1))
        if library().axtr_run(self.grid,s,1,None):
            raise ValueError('Integration left the electronic grid')
        return tuple(s)

    def scan(self,left,right=100.,three=True):
        return self.last((H,H,H if three else 0.,-left,0.,right,0.,0.,0.),0.,0)

    def run(self,initial,dt,n,count,engine='rattle'):
        check(engine in ('rattle','rust'),'Unknown backend')
        a=native_state(initial,dt,0,1)
        b=native_state(initial,dt,n,count)
        if engine=='rattle':
            command=os.environ.get('AXIOM_TRIAD_RT') or BIN/'triad-rt'
            output=subprocess.run([command],input=self.raw+ROW.pack(*a)+ROW.pack(*b),
                                  capture_output=True,timeout=120)
            check(output.returncode==0 and len(output.stdout)==(count+1)*ROW.size,
                  f'Rattle failed with code {output.returncode}')
            return list(ROW.iter_unpack(output.stdout))
        check(library().axtr_valid(self.grid),'Invalid table')
        data=(Slice*count)()
        s=Slice(*b)
        x=self.last(initial,dt,0)
        if library().axtr_run(self.grid,s,count,data):
            raise ValueError('Integration left the electronic grid')
        return [x]+[tuple(d) for d in data]


def internal(frame,j):
    a,b=frame[j],frame[j+1]
    reduced=a*b/(a+b)
    return .5*AMU*reduced*(frame[6+j]-frame[7+j])**2 +frame[16+j]


def diagnose(frame):
    # Sufficient asymptotic criterion. An isolated negative-energy pair
    # cannot stretch beyond CUT. Even at that extension the third atom
    # cannot feel it again if the receding pair COM is this far away.
    triple=frame[2]>0
    count=3 if triple else 2
    for j in range(count-1):
        e=internal(frame,j)
        if e>=0:continue
        if not triple:
            return dict(outcome='12',internal_eV=e,outgoing_eV=None,relative_eV=None)
        a,b=frame[j],frame[j+1]
        k=2 if j==0 else 0
        sign=1 if j==0 else -1
        x=(a*frame[3+j]+b*frame[4+j])/(a+b)
        v=(a*frame[6+j]+b*frame[7+j])/(a+b)
        if (sign*(frame[k+3]-x)>CUT*(1+(a if j==0 else b)/(a+b))
             and sign*(frame[k+6]-v)>0.):
            c=frame[k]
            rel=.5*AMU*(c*(a+b)/(a+b+c))*(frame[6+k]-v)**2
            return dict(outcome=('12' if j==0 else '23'),internal_eV=e,
                        outgoing_eV=.5*AMU*c*frame[6+k]**2,relative_eV=rel)
    free=all(frame[4+j]-frame[3+j]>=CUT and frame[7+j]>=frame[6+j] for j in range(count-1))
    return dict(outcome='free' if free else 'pending',internal_eV=None,
                outgoing_eV=None,relative_eV=None)


def capture(seed=31,count=3):
    # Same native radiative recombination implementation as the 96-molecule runs.
    sys.path[:0]=[str(PROJECT/'matter/python'),str(PROJECT/'python')]
    from axiom import Plasma
    check(count in (2,3) and 1<=seed<2**63,'Invalid seed or atom count')
    gas=Plasma(count,seed)
    result=[]
    for _ in range(count):
        q=gas.event()
        check(q and q.emission==1,'Expected an electron capture')
        result.append(dict(proton=int(q.proton),electron=int(q.electron),
                           seconds=gas.state.time_s,photon_eV=q.photon_eV,
                           kinetic_eV=q.kinetic_eV,wavelength_nm=q.wavelength_nm))
    check(gas.state.atoms==count and gas.state.emitted==count and not gas.state.absorbed,
          'Incomplete initial inventory')
    return result
