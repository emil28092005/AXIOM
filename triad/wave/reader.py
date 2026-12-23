"""Read self-contained AXQW0001 display records, independently of Vulkan."""
from dataclasses import dataclass
from math import fsum, isfinite
from pathlib import Path
from struct import Struct, unpack_from
from zlib import crc32

HEADER=Struct('<8s8I8d')
RAW=Struct('<8s2Id')
FIELDS='fs norm edge wall inside U_eV x_A y_A swap_l2 left_region right_region P12 P23 rest'.split()


def need(ok,message):
    if not ok:
        raise ValueError(message)


@dataclass
class Frame:
    t:float
    measures:dict
    left:tuple
    right:tuple
    image:memoryview


class Wave:
    def __init__(self,path,verify=True):
        self.path=Path(path)
        if self.path.is_dir():self.path/='motion.axw'
        need(104<=self.path.stat().st_size<=44_000_000,'Invalid wave file size')
        b=self.path.read_bytes()
        (tag,self.n,self.pixels,self.per_fs,self.count,self.stride,m,self.fs,
         self.source,self.origin,self.L,self.dt,self.energy,self.delay,self.sigma,
         self.start,self.wall)=HEADER.unpack_from(b)
        need(tag==b'AXQW0001' and self.n in (1024,2048) and self.pixels==256
             and 50<=self.per_fs<=400 and 1<m<=32 and 2<=self.fs<=160
             and 0<self.stride<=2*self.per_fs and 2<=self.count<=641
             and (self.count-1)*self.stride==self.fs*self.per_fs,'Wave clock or grid')
        need(self.origin==-.5 and 20<=self.L<=52 and self.L/self.n<=.034 and
             self.dt==1./self.per_fs and .05<=self.energy<=2.5 and abs(self.delay)<=16.
             and .18<=self.sigma<=.65 and 7<=self.start<=15 and .2<=self.wall<=4.,
             'Invalid initial wave')
        self.size=self.pixels**2
        self.row=Struct('<%dd'%(len(FIELDS)+2*m))
        self.base=HEADER.size+8*m
        self.step=self.row.size+self.size
        need(len(b)==self.base+self.step*self.count+4 and
             crc32(b[:-4])==unpack_from('<I',b,len(b)-4)[0],'Damaged AXW')
        self.data=memoryview(b)
        self.crc=crc32(b[:-4])
        self.energies=unpack_from('<%dd'%m,b,HEADER.size)
        need(all(-6.<v<0. for v in self.energies) and
             all(a<b for a,b in zip(self.energies,self.energies[1:])),'Invalid spectrum')
        if verify:
            for i in range(self.count):
                self.frame(i)

    def frame(self,index):
        need(0<=index<self.count,'Frame out of bounds')
        pos=self.base+index*self.step
        values=self.row.unpack_from(self.data,pos)
        need(all(isfinite(v) for v in values),'Non-finite wave record')
        q=dict(zip(FIELDS,values))
        a=len(FIELDS)
        b=a+len(self.energies)
        left,right=values[a:b],values[b:]
        need(q['fs']==index*self.stride/self.per_fs and abs(q['norm']-1.)<1.e-7 and
             q['edge']>=0. and q['wall']>=0. and min(*left,*right)>=0.,'Clock or probability')
        need(abs(q['P12']-fsum(left))<1.e-12 and abs(q['P23']-fsum(right))<1.e-12
             and abs(1.-q['rest']-q['P12']-q['P23'])<1.e-12 and
             q['P12']<=q['left_region']+1.e-10 and q['P23']<=q['right_region']+1.e-10,
             'Invalid projected fractions')
        return Frame(q['fs'],q,left,right,self.data[pos+self.row.size:pos+self.step])

    def at(self,time_fs):
        sample=round(time_fs*self.per_fs/self.stride)
        return self.frame(sample)

    def matches(self,table):
        return crc32(Path(table).read_bytes())==self.source

    def final_field(self,file=None):
        path=Path(file) if file else self.path.with_name('final.wfn')
        need(path.stat().st_size==RAW.size+16*self.n**2+4,'Field size')
        b=path.read_bytes()
        need(RAW.unpack_from(b)==(b'AXWF0001',self.source,self.n,self.fs)
             and crc32(b[:-4])==unpack_from('<I',b,len(b)-4)[0],'Field header or CRC')
        return memoryview(b)[RAW.size:-4]


if __name__=='__main__':
    from argparse import ArgumentParser
    p=ArgumentParser(description=__doc__)
    p.add_argument('file',type=Path)
    p.add_argument('--time',type=float)
    a=p.parse_args()
    w=Wave(a.file)
    print(w.n,w.count,'frames',w.dt,'fs/step,',len(w.energies),'levels')
    print(w.at(w.fs if a.time is None else a.time).measures)
