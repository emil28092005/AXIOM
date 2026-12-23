"""Python interface to AXIOM's paired RPMD motion. No external packages."""
import ctypes as c
from functools import lru_cache
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
N = 96
U32, U64, Double = c.c_uint32, c.c_uint64, c.c_double


class Vec(c.Structure):
    _fields_ = [(k, Double) for k in 'xyz']

    def __iter__(self):
        return iter((self.x, self.y, self.z))


class Info(c.Structure):
    _fields_ = [(k,U32) for k in ('beads','substeps','elapsed_fs','impulses')] + [
        ('seed',U64),('box',Vec),('initial_temperature_K',Double),('input_crc32',U32),('traced',U32),
        ('proton',U32*192),('electron',U32*192),('chamber_seed',U64*24)]


class Event(c.Structure):
    _fields_ = [('time_fs',U32),('molecule',U32),('delta_m_s',Vec),('work_eV',Double)]


class Arm(c.Structure):
    _fields_ = [(k,Double) for k in ('kinetic_eV','spring_eV','potential_eV','residual_eV')] + [
        ('position',Vec*N),('velocity',Vec*N)]

    @property
    def total(self):
        return self.kinetic_eV+self.spring_eV+self.potential_eV


class Frame(c.Structure):
    _fields_ = [('time_fs',U32),('impulses',U32),('work_eV',Double),('arm',Arm*2)]


@lru_cache(maxsize=1)
def library():
    library = 'libaxiom_response.so'
    path = os.environ.get('AXIOM_RESPONSE_LIBRARY') or next((p for p in (ROOT/'bin'/library,
             ROOT/'lib'/library) if p.is_file()),ROOT/'bin'/library)
    lib = c.CDLL(str(path))
    ptr, text, num = c.c_void_p, c.c_char_p, c.c_int
    P = c.POINTER
    calls = {
        'open': (ptr,text,U64,num,num), 'restore': (ptr,text,num), 'close': (None,ptr),
        'error': (text,), 'describe': (num,ptr,P(Info)), 'read': (num,ptr,num,P(Frame)),
        'event': (num,ptr,num,P(Event)), 'kick': (num,ptr,num,Vec), 'advance': (num,ptr,num),
        'reset': (num,ptr,U64,num), 'save': (num,ptr,text),
        'plane': (num,ptr,num,num,P(Vec),P(Vec))
    }
    for name,(result,*args) in calls.items():
        fn = getattr(lib,'axrp_'+name)
        fn.restype = result
        fn.argtypes = args
    return lib


def integer(i,limit=2**31):
    if not isinstance(i,int) or not -limit <= i < limit:
        raise ValueError('Integer out of bounds')
    return i


def source_file(source):
    file = Path(source)
    if file.is_dir():
        for name in ('response.axj','isobar.axn','last.axt','4K.axp'):
            if (file/name).is_file():
                return file/name
    return file


class World:
    """One owned world. Acquire it in a with-statement or call close()."""
    _p = None

    def __init__(self, source, seed=42, substeps=2, threads=4):
        self.lib = library()
        file = source_file(source)
        name = os.fsencode(file)
        if file.suffix.lower()=='.axj':
            self._p = self.lib.axrp_restore(name,integer(threads))
        else:
            self._p = self.lib.axrp_open(name,integer(seed,2**53),integer(substeps),integer(threads))
        if not self._p:
            self._fail()

    def _fail(self):
        raise ValueError(self.lib.axrp_error().decode(errors='replace'))

    def _run(self,operation,*args):
        if not self._p:
            raise RuntimeError('World is closed')
        if getattr(self.lib,'axrp_'+operation)(self._p,*args):
            self._fail()

    def close(self):
        if self._p:
            self.lib.axrp_close(self._p)
            self._p = None

    def __enter__(self):
        return self

    def __exit__(self,*exc):
        self.close()

    def __del__(self):
        self.close()

    def info(self):
        info = Info()
        self._run('describe',c.byref(info))
        return info

    def read(self,index=-1):
        frame = Frame()
        self._run('read',integer(index),c.byref(frame))
        return frame

    def event(self,index):
        event = Event()
        self._run('event',integer(index),c.byref(event))
        return event

    def advance(self,fs=1):
        self._run('advance',integer(fs))

    def kick(self,molecule,delta_m_s):
        x,y,z = delta_m_s
        self._run('kick',integer(molecule),Vec(x,y,z))

    def reset(self,seed=42,substeps=2):
        self._run('reset',integer(seed,2**53),integer(substeps))

    def plane(self,arm,slice_id):
        x, v = (Vec*N)(), (Vec*N)()
        self._run('plane',integer(arm),integer(slice_id),x,v)
        return x, v

    def save(self,file):
        self._run('save',os.fsencode(file))
