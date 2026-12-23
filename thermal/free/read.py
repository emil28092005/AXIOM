"""Independent AXVC0001 reader. No native library required."""
from dataclasses import dataclass
from math import dist, fsum, hypot, isfinite
from pathlib import Path
from struct import Struct
from zlib import crc32

COUNT=96
PERIOD=20
INFO=Struct('<3d4I384I24Q')
EVENT=Struct('<II8d')
STATE=Struct('<579d')
CRC=Struct('<I')
MASS=2*1.00782503223*103.64269652680505/8.617333262145e-5


def check(ok,message):
    if not ok:
        raise ValueError(message)


def vectors(data):
    return tuple(zip(*[iter(data)]*3))


@dataclass(frozen=True)
class Sample:
    r: tuple
    v: tuple
    t: float
    heat: float
    work: float

    @property
    def kinetic(self):
        return .5*MASS*fsum(x*x for p in self.v for x in p)

    @property
    def center(self):
        return tuple(fsum(row)/COUNT for row in zip(*self.r))

    @property
    def drift(self):
        return tuple(fsum(row)/COUNT for row in zip(*self.v))

    @property
    def radius(self):
        c=self.center
        return (fsum(dist(p,c)**2 for p in self.r)/COUNT)**.5

    @property
    def spin(self):
        c=self.center
        return tuple(fsum((p[i]-c[i])*v[j]-(p[j]-c[j])*v[i] for p,v in zip(self.r,self.v))
                     for i,j in ((1,2),(2,0),(0,1)))

    def nearest(self,id):
        return min(dist(p,self.r[id-1]) for i,p in enumerate(self.r,1) if i!=id)


def graph(r,link=5.5):
    """Single linkage using explicit connected sets, independent of energy."""
    g=[[i] for i in range(COUNT)]
    for i,p in enumerate(r):
        for j,q in enumerate(r[:i]):
            if g[i] is not g[j] and dist(p,q)<=link:
                merged=g[i]+g[j]
                for k in merged:
                    g[k]=merged
    return sorted((len(v) for i,v in enumerate(g) if v[0]==i),reverse=True)


class Recording:
    def __init__(self,path):
        self.path=Path(path)
        check(0<self.path.stat().st_size<=48000000,'Invalid file size')
        b=self.path.read_bytes()
        check(b[:8]==b'AXVC0001' and crc32(memoryview(b)[:-4])==CRC.unpack_from(b,len(b)-4)[0],
              'Invalid AXU checksum or version')
        self.blob=b
        d=INFO.unpack_from(b,8)
        self.sigma,self.tau1,self.tau2,self.release,self.substeps,self.fs,self.hits=d[:7]
        self.p,self.e,self.seeds=d[7:199],d[199:391],d[391:]
        for row in (self.p,self.e):
            check(len(set(row))==192 and all((v-1)//8==j//8 for j,v in enumerate(row)),'Bad labels')
        check(min(self.seeds)>0 and len(set(self.seeds))==24,'Bad source IDs')
        check(.25<=self.sigma<=.48 and self.fs<=200000 and not self.fs%PERIOD and
              self.substeps in (1,2,4,8) and self.hits<=256,'Unexpected recording parameters')
        self.records=8+INFO.size+STATE.size
        self.offset=self.records+EVENT.size*self.hits
        check(len(b)==self.offset+STATE.size*(1+self.fs//PERIOD)+4,'Bad AXU length')
        self.initial=self.unpack(8+INFO.size)
        check(self.initial.t==self.initial.heat==self.initial.work==0,'Unexpected first frame')
        self.events=tuple(EVENT.unpack_from(b,self.records+i*EVENT.size) for i in range(self.hits))
        t=0
        for tick,id,*values in self.events:
            check(t<=tick<=self.fs and not tick%PERIOD and 1<=id<=COUNT and all(map(isfinite,values)) and
                  0<hypot(*values[:3])<=3000.000000001,'Invalid AXU hit')
            t=tick

    def unpack(self,offset):
        x=STATE.unpack_from(self.blob,offset)
        return Sample(vectors(x[:288]),vectors(x[288:576]),*x[576:])

    def frame(self,fs):
        check(0<=fs<=self.fs and fs%PERIOD==0,'Frame outside recording')
        f=self.unpack(self.offset+fs//PERIOD*STATE.size)
        check(f.t==fs,'Inconsistent time')
        return f

    def interval(self,first,last):
        check(0<=first<=last<=self.fs and not first%PERIOD and not last%PERIOD,'Bad interval')
        return memoryview(self.blob)[self.offset+first//PERIOD*STATE.size:
                                     self.offset+(last//PERIOD+1)*STATE.size]

    def frames(self,first=0):
        for t in range(first,self.fs+1,PERIOD):
            yield self.frame(t)
