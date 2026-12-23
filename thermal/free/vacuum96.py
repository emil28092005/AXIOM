"""AXIOM. Self-bound wave-packet trajectories, standard Python only."""
import ctypes as c
from functools import lru_cache
from math import hypot
import os
from pathlib import Path

HERE=Path(__file__).resolve().parent
PROJECT=HERE.parents[1]
DEMO=next((x/'layers/free' for x in (PROJECT/'sample',PROJECT/'samples',HERE/'sample')
           if (x/'layers/free/input').is_dir()), PROJECT/'sample/layers/free')
N=96
PERIOD=20
U32,U64,F=c.c_uint32,c.c_uint64,c.c_double


def integer(i):
    if not isinstance(i,int) or not 0<=i<2**31:
        raise ValueError('Integer out of bounds')
    return i


class Vec(c.Structure):
    _fields_=[(i,F) for i in 'xyz']
    def __iter__(self):
        return iter((self.x,self.y,self.z))


class Plan(c.Structure):
    _fields_=[('sigma_A',F),('first_tau_fs',F),('second_tau_fs',F),('release_fs',U32),('substeps',U32)]

    def __init__(self,sigma=.4,first_tau=20.,second_tau=800.,release=10000,substeps=2):
        super().__init__(sigma,first_tau,second_tau,integer(release),integer(substeps))


class Info(c.Structure):
    _fields_=[('plan',Plan),('elapsed_fs',U32),('hits',U32),
              ('proton',U32*192),('electron',U32*192),('chamber_seed',U64*24)]


class Hit(c.Structure):
    _fields_=[('time_fs',U32),('molecule',U32),('delta_m_s',Vec),('work_K',F)]


class Frame(c.Structure):
    _fields_=([(n,U32) for n in ('time_fs','hits','largest','groups','edges','outer')]+
              [(n,F) for n in ('kinetic_K','localization_K','potential_K','heat_K','work_K',
                               'residual_K','radius_A')]+[(n,Vec) for n in ('center','drift','angular')]+
              [('position',Vec*N),('velocity',Vec*N)])

    @property
    def energy(self):
        return self.kinetic_K+self.localization_K+self.potential_K

    def radial(self,molecule,speed):
        if not 1<=integer(molecule)<=N:
            raise ValueError('Use molecule 1..96')
        x=[i-j for i,j in zip(self.position[molecule-1],self.center)]
        return tuple(v*speed/hypot(*x) for v in x)


@lru_cache(maxsize=1)
def library():
    name='libaxiom_vacuum.so'
    path=os.environ.get('AXIOM_VACUUM_LIBRARY') or next((p/name for p in (PROJECT/'bin',PROJECT/'lib')
                                                        if (p/name).is_file()),PROJECT/'bin'/name)
    lib=c.CDLL(str(path))
    ptr,txt,num,P=c.c_void_p,c.c_char_p,c.c_int,c.POINTER
    calls={
        'open':(ptr,txt,P(Plan)), 'restore':(ptr,txt), 'close':(None,ptr), 'error':(txt,),
        'describe':(num,ptr,P(Info)), 'read':(num,ptr,num,P(Frame)), 'event':(num,ptr,num,P(Hit)),
        'kick':(num,ptr,num,Vec), 'advance':(num,ptr,num), 'trim':(num,ptr,num,num),
        'save':(num,ptr,txt), 'replay':(num,ptr), 'pair':(num,ptr,F,P(F),P(F))}
    for key,(result,*args) in calls.items():
        fn=getattr(lib,'axvc_'+key)
        fn.restype=result
        fn.argtypes=args
    return lib


class World:
    """One single-threaded world. Advance, rewind or branch at any saved frame."""
    handle=None

    def __init__(self,source=DEMO,plan=None):
        self.lib=library()
        source=Path(source)
        if source.is_dir() and (source/'vacuum.axu').is_file():
            source=source/'vacuum.axu'
        if source.suffix.lower()=='.axu':
            if plan is not None:
                raise ValueError('Cannot change a recorded plan')
            self.handle=self.lib.axvc_restore(os.fsencode(source))
        else:
            self.handle=self.lib.axvc_open(os.fsencode(source),None if plan is None else c.byref(plan))
        if not self.handle:
            self.fail()

    def fail(self):
        raise ValueError(self.lib.axvc_error().decode(errors='replace'))

    def run(self,fn,*args):
        if not self.handle:
            raise RuntimeError('World is closed')
        if getattr(self.lib,'axvc_'+fn)(self.handle,*args):
            self.fail()

    def __enter__(self):
        return self

    def __exit__(self,*exc):
        self.close()

    def close(self):
        if self.handle:
            self.lib.axvc_close(self.handle)
            self.handle=None

    def __del__(self):
        self.close()

    @property
    def info(self):
        d=Info()
        self.run('describe',c.byref(d))
        return d

    def frame(self,fs=None):
        if fs is not None and integer(fs)%PERIOD:
            raise ValueError('Choose a multiple of 20 fs')
        f=Frame()
        self.run('read',-1 if fs is None else fs//PERIOD,c.byref(f))
        return f

    def frames(self):
        for t in range(0,self.info.elapsed_fs+1,PERIOD):
            yield self.frame(t)

    def hit(self,index):
        h=Hit()
        self.run('event',integer(index),c.byref(h))
        return h

    def kick(self,molecule,delta):
        x,y,z=delta
        self.run('kick',integer(molecule),Vec(x,y,z))

    def advance(self,fs):
        self.run('advance',integer(fs))

    def trim(self,fs,clear=True):
        self.run('trim',integer(fs),int(bool(clear)))

    def replay(self):
        self.run('replay')

    def save(self,file):
        self.run('save',os.fsencode(file))

    def pair(self,r):
        u,d=F(),F()
        self.run('pair',r,c.byref(u),c.byref(d))
        return u.value,d.value
