"""Compare the interpolated H3 surface with direct electronic calculations."""
from argparse import ArgumentParser
from collections import defaultdict
import csv
import json
from math import sqrt,fsum
from pathlib import Path
import struct
import zlib

from motion import Motion
from table import BASES,HERE,RADII,EV,check,create
from triad import Surface

# FCI column of Tables V and VI, Al-Saidi et al., JCP 126, 194105.
LITERATURE=[('aug-cc-pvdz',1.757,1.757,-1.649328),
            ('aug-cc-pvtz',1.757,1.757,-1.657013),
            ('aug-cc-pvtz',1.400,6.000,-1.672535)]
BOHR=.52917721092  # value used by PySCF 2.15.1 to specify the reference geometries


def literature(points):
    subset=[p for p in points if p['set']=='literature']
    errors=[]
    for p,(basis,x,y,ref) in zip(subset,LITERATURE,strict=True):
        check(p['basis']==basis and abs(float(p['x_A'])-x*BOHR)<1.e-10 and
              abs(float(p['y_A'])-y*BOHR)<1.e-10,'Wrong literature point')
        diff=float(p['total_Ha'])-ref
        check(abs(diff)<1.e-6,'FCI calculation differs from the published reference')
        errors.append(dict(basis=basis,x_bohr=x,y_bohr=y,Ha=float(p['total_Ha']),
                           reference_Ha=ref,delta_eV=diff*EV))
    return errors


def stats(errors):
    return dict(n=len(errors),peak=max(map(abs,errors)),
                rms=sqrt(fsum(a*a for a in errors)/len(errors)))


def stationary(surface,triple):
    def value(r):
        return surface.scan(r,r if triple else 80.)
    low,high=(.8,1.1) if triple else (.6,.84)
    check(value(low)[13]<0.<value(high)[13],'No stationary point')
    for _ in range(52):
        mid=(low+high)/2.
        if value(mid)[13]>0.:high=mid
        else:low=mid
    r=(low+high)/2.
    z=value(r)
    if triple:
        check(z[11]>surface.scan(r-.03,r+.03)[11] and z[11]<value(r+.03)[11],
              'Not a saddle on the collinear surface')
    return dict(r_A=r,U_eV=z[11])


def electronic(points,s):
    groups=defaultdict(list)
    gradient=defaultdict(dict)
    spin=[]
    symmetry=[]
    subset=[row for row in points if row['basis']==s.basis]
    for p in subset:
        kind=p['set']
        x=float(p['x_A'])
        y=float(p['y_A'] or 100.)
        triple=bool(p['y_A'])
        target=(float(p['total_Ha'])-float(p['H_Ha'])*(2+int(triple)))*EV
        check(abs(target-float(p['V_eV']))<1.e-10,'Dissociation limit')
        spin.append(float(p['S2'])-(.75 if triple else 0.))
        f=s.scan(x,y,triple)
        groups[kind].append(f[11]-target)
        if kind=='gradient':
            gradient[y][round(x,7)]=target
        if triple:
            mirror=s.scan(y,x)
            symmetry.extend([f[11]-mirror[11],f[13]+mirror[15],f[14]+mirror[14],f[15]+mirror[13]])
    gradients=[]
    for y,table in gradient.items():
        x=sorted(table)[2]
        def central(h):
            return (table[round(x+h,7)]-table[round(x-h,7)])/(2*h)
        d=(4*central(.0001)-central(.0002))/3
        f=s.scan(x,y)[13]
        gradients.append(dict(x_A=x,y_A=y,FCI_eV_A=d,force_1_eV_A=f,delta=f-d))
    check(len(subset)==148 and len(gradients)==5,'Missing independent tests')
    isolated=stationary(s,False)
    saddle=stationary(s,True)
    check(max(map(abs,spin))<1.e-6 and max(map(abs,symmetry))<1.e-9,'Spin or reflection failed')
    return dict(energy_eV={k:stats(v) for k,v in groups.items()},spin=stats(spin),
                reflection=stats(symmetry),gradient_eV_A=stats([v['delta'] for v in gradients]),
                gradient_details=gradients,isolated=isolated,saddle=saddle,
                exchange_barrier_eV=saddle['U_eV']-isolated['U_eV'])


def cloud(s,directory):
    b=(directory/'density.axe').read_bytes()
    tag,crc,stride,count,z,r,channels,radius=struct.unpack_from('<8s6Id',b)
    check((tag,crc,stride,count,z,r,channels,radius)==(b'AXED0001',s.crc,5,201,768,128,2,4.5)
          and zlib.crc32(b[:-4])==int.from_bytes(b[-4:],'little'),'Density metadata')
    q=Motion.open(directory)
    check(len(q.rows)==1001 and q.meta['basis']==s.basis,'Classical track does not match')
    offset=40
    errors=[]
    with (directory/'density.csv').open() as data:
        for i,row in zip(range(count),csv.DictReader(data),strict=True):
            n=struct.unpack_from('<I',b,offset)[0]
            offset+=4
            v=struct.unpack_from('<14d',b,offset)
            check(tuple(map(float,row.values()))==v,'Density CSV and AXE are not identical')
            check(v[0]==i*.5 and v[3:6]==q.rows[i*stride][3:6] and
                  abs(v[7]-v[8]-q.rows[i*stride][11])<1.e-11,'Coordinates or energies differ')
            data_bytes=zlib.decompress(b[offset+112:offset+n])
            check(len(data_bytes)==z*r*2 and max(data_bytes)>175,'Decoded image')
            errors.append([v[8],v[9]-3,v[10]-3,v[11]-3,v[12],v[13]-.75])
            offset+=n
    check(offset==len(b)-4,'Unexpected trailer')
    labels=('delta_V_eV','trace','integral','column','cylindrical','spin')
    return {k:stats(d) for k,d in zip(labels,zip(*errors),strict=True)}


def run(bases,with_density=True):
    with (HERE/'data/checkpoints.csv').open() as f:
        points=list(csv.DictReader(f))
    check(len(points)==299,'Point count')
    results={'reference':literature(points)}
    for basis in bases:
        s=Surface(basis)
        check(create(HERE/'data'/(basis+'.csv'))==s.raw,'Stale interpolation')
        q=electronic(points,s)
        if with_density:q['density']=cloud(s,HERE/'data'/basis)
        results[basis]=q
    return results


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('--basis',nargs='+',choices=BASES,default=list(BASES))
    parser.add_argument('--no-density',action='store_true')
    parser.add_argument('--out',type=Path)
    params=parser.parse_args()
    summary=json.dumps(run(params.basis,not params.no_density),allow_nan=False,indent=2)+'\n'
    print(summary,end='')
    if params.out:params.out.write_text(summary)
