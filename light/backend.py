"""Cross-replay the relativistic vertices with Rattle or the C ABI."""
from ctypes import CDLL, c_double, c_int, POINTER
from functools import lru_cache
from math import isfinite
import os
from pathlib import Path
from struct import Struct
import subprocess

from kinematics import check,differential_bw

PROJECT=Path(__file__).resolve().parent.parent
BIN=PROJECT/'bin'
ROW=Struct('<24d')
State=c_double*24
CODES={'p':2,'e-':1,'H':3,'Hbar':3}


@lru_cache(maxsize=1)
def library():
    options=[BIN/'libaxiom_light.so',PROJECT/'lib/libaxiom_light.so']
    lib=CDLL(os.environ.get('AXIOM_LIGHT_LIBRARY') or next((x for x in options if x.is_file()),options[0]))
    lib.axli_run.argtypes=[POINTER(State)]
    lib.axli_run.restype=c_int
    return lib


def batch(rows,engine):
    check(engine in ('rust','rattle'),'Unknown light implementation')
    if engine=='rust':
        lib=library()
        out=[]
        for row in rows:
            s=State(*row)
            if lib.axli_run(s)!=0:s[0]=0.
            out.append(tuple(s))
        return out
    b=b''.join(ROW.pack(*r) for r in rows)
    exe=os.environ.get('AXIOM_LIGHT_RT') or BIN/'light-rt'
    ans=subprocess.run([exe],input=b,capture_output=True,timeout=60)
    check(ans.returncode==0 and len(ans.stdout)==len(b),'Native light driver failed')
    return list(ROW.iter_unpack(ans.stdout))


def inputs(vertex,source=None):
    a,b=vertex['incoming'] if source is None else source
    return tuple(map(float,(CODES[vertex['event']],*a,*b,*vertex['direction'],*([0]*12))))


def verify(result,engine):
    # Replay pair creation, then actually feed these native outputs into
    # recombination. The reference does not supply those intermediate states.
    events=result.events
    first=[v for v in events if v['event'] in ('p','e-')]
    second=[v for v in events if v['event'] in ('H','Hbar')]
    products=batch([inputs(v) for v in first],engine)
    sources=[]
    for i in range(0,len(products),2):
        for offset in (12,16):
            couple=[products[j][offset:offset+4] for j in (i,i+1)]
            sources.append(inputs(second[len(sources)],couple))
    after=batch(sources,engine)
    worst=0.
    residual=0.
    recoil=0.
    angular=0.
    for ref,got in zip(first+second,products+after,strict=True):
        check(got[0]==CODES[ref['event']] and all(isfinite(z) for z in got),'Native vertex rejected')
        target=[float(x) for a in ref['outgoing'] for x in a]
        worst=max(worst,max(abs(x-y) for x,y in zip(target,got[12:20],strict=True)))
        residual=max(residual,max(abs(got[1+j]+got[5+j]-got[12+j]-got[16+j]) for j in range(4)))
        if got[0]==3.:
            recoil=max(recoil,abs(got[22]-float(ref['photon_lab_eV'])))
        if got[0]==1.:
            ds=float(differential_bw(ref['w_eV'],ref['cosine']))
            angular=max(angular,abs(got[23]/ds-1.))
    check(worst<1.e-4 and residual<1.e-4 and recoil<1.e-8 and angular<1.e-10,'Native event mismatch')
    return dict(engine=engine,vertices=len(events),max_component_eV=worst,
                max_imbalance_eV=residual,max_photon_eV=recoil,max_dsigma_rel=angular)
