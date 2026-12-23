"""Sample the one-electron density on the actual classical nuclear path."""
from argparse import ArgumentParser
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache
import csv
from math import pi
from pathlib import Path
import struct
import zlib

from generate import solve,atom,EV,np,need
from pyscf.lib import param
from motion import Motion

# One half of an axially symmetric section. Rows store cylindrical radius.
Z=768
R=128
RADIUS=4.5
HEADER=struct.Struct('<8s6Id')
ROW=struct.Struct('<14d')
COLUMNS='fs left_A right_A x1_A x2_A x3_A total_Ha V_eV dV_eV trace integral projection anisotropy S2'.split()


@lru_cache(maxsize=1)
def projection():
    # Integrate rho(sqrt(y^2+t^2),z) over t on a circular cross-section.
    # A matrix represents Gauss-Legendre integration of the piecewise
    # quintic interpolant in squared radius, with symmetric endpoints.
    r=np.linspace(0.,RADIUS,R)
    u,w=np.polynomial.legendre.leggauss(256)
    out=np.zeros((R,R))
    for k,y in enumerate(r):
        high=np.sqrt(RADIUS*RADIUS-y*y)
        d=y*y+(.5*high*(u+1.))**2
        i=np.minimum(R-2,np.searchsorted(r*r,d,side='right')-1)
        base=np.clip(i-2,0,R-6)
        for j in range(6):
            weight=w*high
            for m in range(6):
                if m==j:continue
                q=r[base+m]**2
                weight=weight*(d-q)/(r[base+j]**2-q)
            np.add.at(out[k],base+j,weight)
    return out


def rho(mol,d,coords):
    a=mol.eval_gto('GTOval_sph',coords/param.BOHR)
    return np.einsum('ij,ij->i',a@d,a)/param.BOHR**3


def encode(data):
    # Same log scale for all times. Store a separate density and column.
    need(np.min(data)>-1.e-10 and np.max(data)<8.,'Invalid density')
    return np.clip(np.rint(255.+14.*np.log(np.maximum(1.e-25,data)/8.)),0,255).astype(np.uint8).tobytes()


def sample(task):
    directory,basis,index,s=task
    loc=directory/f'{index:05}.bin'
    if loc.is_file():
        buf=loc.read_bytes()
        meta=ROW.unpack_from(buf)
        need(meta[0]==index*.1 and meta[3:6]==s[3:6] and
             len(zlib.decompress(buf[ROW.size:]))==Z*R*2,'Mismatched cache')
        return buf
    x,y=s[4]-s[3],s[5]-s[4]
    result,mol,d=solve(x,y,basis,density=True)
    total,spin,guard,error=result
    trace=np.trace(d@mol.intor_symmetric('int1e_ovlp'))
    v=(total-3.*atom(basis))*EV
    need(abs(trace-3.)<1.e-7 and abs(v-s[11])<.001,'Electron count or energy mismatch')
    left,right=s[3]-RADIUS,s[5]+RADIUS
    radial=np.linspace(0.,RADIUS,R)
    axis=np.linspace(left,right,Z)-s[4]
    coords=np.zeros((R,Z,3))
    coords[:,:,0]=radial[:,None]
    coords[:,:,2]=axis[None,:]
    coords=coords.reshape(-1,3)
    section=rho(mol,d,coords).reshape(R,Z)
    selected=coords.reshape(R,Z,3)[::6,::7].reshape(-1,3).copy()
    selected[:,1]=selected[:,0]/np.sqrt(2.)
    selected[:,0]=selected[:,1]
    circular=np.max(np.abs(section[::6,::7].ravel()-rho(mol,d,selected)))
    column=projection()@section
    # Composite trapezoid along z, Simpson with a final trapezoid in rho.
    def integral(a):
        return float(np.sum(a[:,1:-1],axis=1).sum()+.5*np.sum(a[:,0]+a[:,-1]))*(right-left)/(Z-1)
    def radial_sum(a):
        q=a[:-1].copy()
        q[1:-1:2]*=4.
        q[2:-1:2]*=2.
        return RADIUS/(R-1)*(integral(q)/3+integral(a[-2:])*.5)
    integrated=2*pi*radial_sum(section*radial[:,None])
    projected=2*radial_sum(column)
    need(abs(integrated-3.)<.003 and abs(projected-3.)<.001 and circular<1.e-6,
         ('Numerical density',index,integrated,projected,circular))
    metadata=ROW.pack(index*.1,left,right,*s[3:6],total,v,v-s[11],trace,integrated,projected,circular,spin)
    buf=metadata+zlib.compress(encode(section)+encode(column),level=6)
    temp=loc.with_suffix('.next')
    temp.write_bytes(buf)
    temp.replace(loc)
    return buf


def create(record,directory,stride,jobs):
    m=record.meta
    need(len(m['atoms'])==3 and m['direction']==1 and m['fs']<=200,
         'Choose a forward three-atom record up to 200 fs')
    need((len(record.rows)-1)%stride==0,'Sampling stride')
    directory.mkdir(exist_ok=True,parents=True)
    work=directory/(m['basis']+'-'+str(m['table_crc32']))
    work.mkdir(exist_ok=True)
    tasks=[(work,m['basis'],k,f) for k,f in enumerate(record.rows) if not k%stride]
    out=bytearray(HEADER.pack(b'AXED0001',m['table_crc32'],stride,len(tasks),Z,R,2,RADIUS))
    stats=[]
    with ProcessPoolExecutor(jobs) as pool:
        for i,b in enumerate(pool.map(sample,tasks),1):
            stats.append(ROW.unpack_from(b))
            out.extend(struct.pack('<I',len(b)))
            out.extend(b)
            if i%20==0 or i==len(tasks):
                print(i,'of',len(tasks),len(out),'bytes',flush=True)
    out.extend(struct.pack('<I',zlib.crc32(out)))
    path=directory/'density.axe'
    path.write_bytes(out)
    with path.with_suffix('.csv').open('w',newline='') as f:
        writer=csv.writer(f,lineterminator='\n')
        writer.writerow(COLUMNS)
        writer.writerows(stats)
    return np.array(stats)


if __name__=='__main__':
    p=ArgumentParser(description=__doc__)
    p.add_argument('input',type=Path)
    p.add_argument('folder',type=Path)
    p.add_argument('--stride',type=int,default=5,choices=(1,2,5,10,20))
    p.add_argument('--jobs',type=int,default=2,choices=range(1,9))
    a=p.parse_args()
    q=Motion.open(a.input)
    q.verify(False)
    data=create(q,a.folder,a.stride,a.jobs)
    print('Maximum errors in V(eV), trace, N, column and cylindrical symmetry',
          np.max(abs(data[:,8:13]-[0.,3.,3.,3.,0.]),axis=0))
