"""Prepare a neutral inventory, scatter on one surface, replay or reverse."""
from argparse import ArgumentParser
import csv
import json
from math import fsum,isfinite
from pathlib import Path
import struct
import sys
import zlib

from triad import (AMU,BASES,HERE,MASS,ROW,Shot,Surface,capture,check,diagnose,internal)

HEADER=struct.Struct('<8sII')
MAX_FRAMES=24001
STEPS=(50,100,200,400,800)


def invert(row):
    return (*row[:6],*(-v for v in row[6:9]))


def maximum(a,b,fields=slice(0,20)):
    return max(abs(x-y) for x,y in zip(a[fields],b[fields],strict=True))


def formation(rows):
    for i,frame in enumerate(rows):
        if diagnose(frame)['outcome']!='pending':
            return i
    return None


def summary(rows):
    first=formation(rows)
    state=diagnose(rows[-1])
    e0=fsum(rows[0][11:13])
    delta=max(abs(fsum(r[11:13])-e0) for r in rows)
    momentum=max(abs(r[18]-rows[0][18]) for r in rows)
    t0=None if first is None else first/10
    k=len([x for x in rows[0][:3] if x>0])
    cm=rows[-1][18]**2/(2*AMU*sum(rows[-1][:3]))
    ledger=None
    if state['relative_eV'] is not None:
        ledger=state['internal_eV']+state['relative_eV']+cm-e0
    return dict(**state,confirmed_fs=t0,energy_eV=e0,CM_eV=cm,
                min_gap_A=min(min(r[4+i]-r[3+i] for i in range(k-1)) for r in rows),
                max_dE_eV=delta,max_dP_eV_fs_A=momentum,balance_eV=ledger)


def validate(meta,rows):
    check(11<=len(rows)<=MAX_FRAMES and (len(rows)-1)%10==0,'Invalid frame count')
    atoms=meta['atoms']
    basis=meta['basis']
    initial=Shot(meta['energy'],meta['delay'],atoms,meta['distance']).initial()
    steps=meta['per_fs']
    check(basis in BASES and steps in STEPS and meta['fs']*10+1==len(rows)
          and meta['engine'] in ('rattle','rust') and meta['direction'] in (-1,1),
          'Bad trajectory metadata')
    if meta['direction']==1:
        check(maximum(rows[0],initial,slice(0,9))<1.e-12,'Invalid launch')
    else:
        check(maximum(rows[0],initial,slice(0,3))<1.e-12,'Invalid reversed masses')
    events=meta['captures']
    if 'photons' in meta:
        optical_source().check_photons(meta,rows)
    elif 'D' in atoms:
        check(not events,'Deuterium must be supplied directly')
    else:
        check(all(sorted(evt[k] for evt in events)==list(range(1,len(atoms)+1))
                  for k in ('proton','electron')),'Missing capture labels')
        for q in events:
            check(abs(q['photon_eV']-q['kinetic_eV']-13.5984346)<1.e-9 and
                  q['seconds']>=0 and q['wavelength_nm']>0,'Invalid capture')
    for j,f in enumerate(rows):
        check(all(isfinite(a) for a in f) and f[0:3]==initial[:3] and
              f[9]==1./steps and f[10]==(steps//10 if j else 0)
              and f[19]==(len(rows)-1 if j else 1),'Invalid state encoding')
        check(all(f[4+i]-f[3+i]>=.25 for i in range(len(atoms)-1)) and
              max(map(abs,f[3:6]))<1.e6 and max(map(abs,f[6:9]))<1.2 and
              -10<=f[11]<=65 and 0<=f[12]<=150,'Invalid coordinates')
        check(abs(fsum(f[13:16]))<1.e-10 and
              abs(f[18]-AMU*fsum(f[i]*f[6+i] for i in range(3)))<1.e-10 and
              abs(f[12]-.5*AMU*fsum(f[i]*f[6+i]**2 for i in range(3)))<1.e-10,
              'Invalid forces, momentum or kinetic energy')
    check(meta['result']==summary(rows),'Inconsistent result')


def optical_source():
    directory=str(HERE.parent/'light')
    if directory not in sys.path:sys.path.insert(0,directory)
    import bridge
    return bridge


class Motion:
    def __init__(self,metadata,rows):
        validate(metadata,rows)
        self.meta=metadata
        self.rows=rows

    @classmethod
    def open(cls,path):
        p=Path(path)
        if p.is_dir():p=p/'shot.ax3'
        check(HEADER.size+4<p.stat().st_size<=4_000_000,'Invalid file size')
        b=p.read_bytes()
        tag,meta,n=HEADER.unpack_from(b)
        check(tag==b'AXTR0001' and meta<=65536 and n<=MAX_FRAMES and
              len(b)==HEADER.size+meta+n*ROW.size+4 and
              zlib.crc32(b[:-4])==struct.unpack_from('<I',b,len(b)-4)[0],
              'Invalid AX3 checksum or header')
        end=HEADER.size+meta
        return cls(json.loads(b[HEADER.size:end]),list(ROW.iter_unpack(b[end:-4])))

    @classmethod
    def create(cls,shot,surface,fs=100,per_fs=200,seed=31,engine='rattle',start=None,direction=1,events=None,photons=None):
        check(isinstance(fs,int) and 1<=fs<=2400 and per_fs in STEPS and
              direction in (1,-1),'Invalid time')
        if start is None:start=shot.initial()
        if events is None:
            events=[] if 'D' in shot.atoms else capture(seed,len(shot.atoms))
        data=surface.run(start,1./per_fs,per_fs//10,fs*10,engine)
        result=summary(data)
        metadata=dict(atoms=shot.atoms,energy=shot.energy,delay=shot.delay,distance=shot.distance,
                        seed=seed,captures=events,basis=surface.basis,table_crc32=surface.crc,
                        engine=engine,direction=direction,per_fs=per_fs,fs=fs,result=result)
        if photons is not None:metadata["photons"]=photons
        return cls(metadata,data)

    def encode(self):
        meta=json.dumps(self.meta,separators=(',',':'),sort_keys=True,allow_nan=False).encode()
        raw=HEADER.pack(b'AXTR0001',len(meta),len(self.rows))+meta+b''.join(ROW.pack(*r) for r in self.rows)
        return raw+struct.pack('<I',zlib.crc32(raw))

    def verify(self,other=True):
        m=self.meta
        s=Surface(m['basis'])
        check(m['table_crc32']==s.crc,'Different electronic surface')
        if 'photons' in m:
            optical_source().check_photons(m,self.rows)
        elif 'D' not in m['atoms']:
            check(capture(m['seed'],len(m['atoms']))==m['captures'],'Different charge history')
        report={}
        for engine in ([m['engine'],'rust' if m['engine']=='rattle' else 'rattle'] if other else [m['engine']]):
            fresh=s.run(self.rows[0],1./m['per_fs'],m['per_fs']//10,len(self.rows)-1,engine)
            err=max(maximum(x,y) for x,y in zip(fresh,self.rows,strict=True))
            check(err<1.e-7 and diagnose(fresh[-1])['outcome']==m['result']['outcome'],
                  'Backend mismatch '+engine+' '+str(err))
            report[engine]=err
        return report

    def reversed(self,engine=None):
        m=self.meta
        s=Surface(m['basis'])
        check(m['table_crc32']==s.crc,'Different electronic surface')
        check(m['direction']==1,'Provide the original forward run')
        a=Shot(m['energy'],m['delay'],m['atoms'],m['distance'])
        q=Motion.create(a,s,m['fs'],m['per_fs'],m['seed'],engine or m['engine'],
                        invert(self.rows[-1]),-1,m['captures'],m.get('photons'))
        q.meta['return_max_position_A']=max(maximum(x,y,slice(3,6)) for x,y in
                                          zip(self.rows,reversed(q.rows),strict=True))
        q.meta['return_max_velocity_A_fs']=max(maximum(invert(x),y,slice(6,9)) for x,y in
                                              zip(self.rows,reversed(q.rows),strict=True))
        return q

    def save(self,directory,xyz=False):
        directory=Path(directory)
        directory.mkdir(parents=True,exist_ok=False)
        (directory/'shot.ax3').write_bytes(self.encode())
        (directory/'report.json').write_text(json.dumps(self.meta,allow_nan=False,indent=2)+'\n')
        atoms=self.meta['atoms']
        with (directory/'motion.csv').open('w',newline='') as f:
            writer=csv.writer(f,lineterminator='\n')
            writer.writerow('fs x1_A x2_A x3_A v1_A_fs v2_A_fs v3_A_fs U_eV K_eV E_eV F1 F2 F3 V12 V23 Eint12 Eint23 P outcome'.split())
            for i,r in enumerate(self.rows):
                writer.writerow([i/10,r[3],r[4],r[5] if r[2] else None,r[6],r[7],r[8] if r[2] else None,
                                 r[11],r[12],sum(r[11:13]),r[13],r[14],r[15] if r[2] else None,
                                 r[16],r[17] if r[2] else None,internal(r,0),internal(r,1) if r[2] else None,
                                 r[18],diagnose(r)['outcome']])
        if xyz:
            with (directory/'nuclei.xyz').open('w') as f:
                for i,r in enumerate(self.rows):
                    print(len(atoms),file=f)
                    print(f'AXIOM {i/10:.1f} fs   {self.meta["basis"]}   angstrom',file=f)
                    for j,a in enumerate(atoms):
                        print(a,r[3+j],0,0,file=f)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('out',type=Path,nargs='?')
    parser.add_argument('--energy',type=float,default=1.8,help='eV per incoming atom')
    parser.add_argument('--delay',type=float,default=.5,help='Right free-flight delay in fs')
    parser.add_argument('--atoms',default='HHH')
    parser.add_argument('--distance',type=float,default=7.,help='Initial gap in angstrom')
    parser.add_argument('--fs',type=int,default=100)
    parser.add_argument('--basis',choices=BASES,default='cc-pvtz')
    parser.add_argument('--substeps',type=int,choices=STEPS,default=200)
    parser.add_argument('--seed',type=int,default=31)
    parser.add_argument('--engine',choices=('rattle','rust'))
    parser.add_argument('--verify',action='store_true',help='Recompute with Rattle and Rust')
    parser.add_argument('--xyz',action='store_true')
    parser.add_argument('--glb',action='store_true')
    parser.add_argument('--reverse',action='store_true',help='Additional physical return run')
    parser.add_argument('--input',type=Path,help='Read an existing AX3 instead of starting from scratch')
    parser.add_argument('--optical-input',type=Path,help='Generate initial conditions from incoming.axl')
    parser.add_argument('--photons64',help='Base64 of an AXLI-1 input from the viewer')
    parser.add_argument('--stream',action='store_true',help='Base64-encoded binary, for the Vulkan viewer')
    args=parser.parse_args()
    if args.optical_input:
        module=optical_source()
        from experiment import read
        check(not (args.photons64 or args.input),'Specify only one source')
        _,q=module.realize(read(args.optical_input),Surface(args.basis),args.fs,args.substeps,
                            args.seed,args.engine or 'rattle')
    elif args.photons64:
        import base64
        check(len(args.photons64)<50000 and not args.input,'Unexpected optical input')
        source=json.loads(base64.b64decode(args.photons64,validate=True))
        _,q=optical_source().realize(source,Surface(args.basis),args.fs,args.substeps,
                                     args.seed,args.engine or 'rattle')
    elif args.input:
        q=Motion.open(args.input)
    else:
        shot=Shot(args.energy,args.delay,args.atoms,args.distance)
        q=Motion.create(shot,Surface(args.basis),args.fs,args.substeps,args.seed,args.engine or 'rattle')
    if args.verify:q.meta['cross_check']=q.verify()
    reverse=q.reversed(args.engine) if args.reverse else None
    if reverse and args.verify:reverse.meta['cross_check']=reverse.verify()
    if args.stream:
        import base64
        print(base64.b64encode((reverse or q).encode()).decode('ascii'))
        return
    if args.out:
        q.save(args.out,args.xyz)
        if reverse:reverse.save(args.out/'return',args.xyz)
        if args.glb:
            from export3 import save
            save(q,args.out/'shot.glb')
            if reverse:save(reverse,args.out/'return/shot.glb')
    elif args.xyz or args.glb:
        parser.error('An output directory is required for file export')
    print(json.dumps(q.meta,allow_nan=False,indent=2))
    if reverse:print(json.dumps(reverse.meta,allow_nan=False,indent=2))


if __name__=='__main__':
    try:main()
    except (ValueError,TypeError,KeyError,IndexError,OSError,RuntimeError) as exc:
        sys.exit('AXIOM   '+str(exc))
