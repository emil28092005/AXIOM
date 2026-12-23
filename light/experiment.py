"""AXIOM. Prepare, propagate or replay a photon-only conditional history."""
from argparse import ArgumentParser
from base64 import b64encode
import csv
from decimal import Decimal as D,DecimalException
import json
from pathlib import Path
import struct
import sys
import zlib

import backend
from bridge import prepare_shot,realize,ledger,normalize
from controls import comparisons,move_entrance
from kinematics import check
from motion import Motion,Surface,Shot,STEPS,BASES


HEAD=struct.Struct('<8sII')


def encoded(spec):
    body=json.dumps(spec,allow_nan=False,separators=(',',':'),sort_keys=True).encode('ascii')
    return HEAD.pack(b'AXLI0001',len(body),zlib.crc32(body))+body


def read(path):
    if path.is_dir():path=path/'incoming.axl'
    if path.suffix.lower()=='.ax3':
        m=Motion.open(path).meta
        check('photons' in m,'This AX3 does not contain a photon source')
        return m['photons']
    check(32<=path.stat().st_size<=100000,'Invalid optical input size')
    b=path.read_bytes()
    if path.suffix.lower()=='.json':return json.loads(b)
    magic,n,crc=HEAD.unpack_from(b)
    check(magic==b'AXLI0001' and n==len(b)-HEAD.size and crc==zlib.crc32(b[HEAD.size:]),'Invalid AXL file or CRC')
    return json.loads(b[HEAD.size:])


def dump(path,obj):
    path.write_text(json.dumps(obj,ensure_ascii=False,sort_keys=True,indent=2,allow_nan=False)+'\n',encoding='utf-8')


def vertices(path,events):
    with path.open('w',newline='') as f:
        writer=csv.writer(f,lineterminator='\n')
        writer.writerow('cell vertex t_fs x_A y_A z_A side kind E_eV px_eV_c py_eV_c pz_eV_c'.split())
        for v in events:
            for io,kinds,key in [('in','inputs','incoming'),('out','outputs','outgoing')]:
                for k,a in zip(v[kinds],v[key],strict=True):
                    writer.writerow([v['index'],v['event'],*v['at'],io,k,*a])


def calculate(spec,basis='cc-pvtz',fs=100,per_fs=200,seed=31,engine='rattle',verify=False):
    check(1<=seed<2**53,'Seed out of range')
    result,track=realize(spec,Surface(basis),fs,per_fs,seed,engine)
    balance=ledger(result,track)
    cross={}
    if verify:
        cross['vertices']=[backend.verify(result,name) for name in ('rattle','rust')]
        cross['nuclei']=track.verify()
    else:
        cross['vertices']=[backend.verify(result,engine)]
    data=normalize(dict(format='AXLF-1',ledger=balance,events=result.events,
                        result=track.meta['result'],basis=basis,controls=comparisons(spec),checks=cross))
    return track,data


def save(directory,track,report,glb=False,xyz=False):
    spec=track.meta['photons']
    track.save(directory,xyz)
    (directory/'incoming.axl').write_bytes(encoded(spec))
    dump(directory/'incoming.json',spec)
    dump(directory/'events.json',report)
    vertices(directory/'vertices.csv',report['events'])
    if glb:
        from export3 import save as scene
        scene(track,directory/'shot.glb')
    check(read(directory)==spec,'Cannot read the emitted AXL')
    check(Motion.open(directory).encode()==track.encode(),'Cannot restore the optical shot')


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('out',type=Path,nargs='?')
    parser.add_argument('--input',type=Path,help='Resume from incoming.axl, incoming.json or an optical AX3, no inverse stage')
    parser.add_argument('--basis',choices=BASES,default='cc-pvtz')
    parser.add_argument('--seed',type=int,default=31,help='Orientation seed used during inverse preparation')
    parser.add_argument('--delay',type=float,default=.50,help='Target right-hand neutral delay in fs')
    parser.add_argument('--energy',type=float,default=1.8,help='Target eV per incoming neutral')
    parser.add_argument('--proton-gev',default='2.2',help='Reference pair energy in GeV, 2.16 to 2.94')
    parser.add_argument('--relative',default='.30',help='Relative kinetic eV per capture, 0.01 to 20')
    parser.add_argument('--coast',type=int,default=100,help='Drift in the atomic frame before the molecular stage')
    parser.add_argument('--distance',type=float,default=7.,help='Initial inner gap in angstrom')
    parser.add_argument('--offset',help='Move right sources outward for positive A, left for negative A')
    parser.add_argument('--fs',type=int,default=100,help='Time to propagate the three neutral atoms')
    parser.add_argument('--substeps',type=int,choices=STEPS,default=200)
    parser.add_argument('--engine',choices=('rattle','rust'),default='rattle')
    parser.add_argument('--verify',action='store_true',help='Repeat each vertex and nuclear dynamics with both native engines')
    parser.add_argument('--glb',action='store_true')
    parser.add_argument('--xyz',action='store_true')
    parser.add_argument('--stream',action='store_true',help='Viewer input on stdout')
    parser.add_argument('--prepare-only',action='store_true',help='Create only the input for the forward stage')
    args=parser.parse_args()
    if args.input:
        spec=read(args.input)
        check(not args.prepare_only,'An AXL input already specifies all preparation parameters')
    else:
        shot=Shot(args.energy,args.delay,'HHH',args.distance)
        spec=prepare_shot(shot,args.seed,args.proton_gev,args.relative,args.coast)
    if args.offset:
        spec=normalize(move_entrance(spec,args.offset))
    if args.prepare_only:
        check(args.out and not (args.glb or args.xyz or args.verify or args.stream),'Provide a new directory, without result flags')
        args.out.mkdir(exist_ok=False,parents=True)
        (args.out/'incoming.axl').write_bytes(encoded(spec))
        dump(args.out/'incoming.json',spec)
        print('Prepared photon input. No molecular calculation has been run.')
        return
    track,data=calculate(spec,args.basis,args.fs,args.substeps,args.seed,args.engine,args.verify)
    if args.out:
        save(args.out,track,data,args.glb,args.xyz)
    elif args.glb or args.xyz:parser.error('An output directory is needed')
    if args.stream:
        data.update(optical=b64encode(encoded(spec)).decode('ascii'),
                    motion=b64encode(track.encode()).decode('ascii'))
        print(json.dumps(data,separators=(',',':'),allow_nan=False))
    else:
        method='forward propagation from AXL' if args.input else 'inverse preparation and forward propagation'
        print('Conditional photon history,',method)
        print('12 gamma -> 3p + 3pbar + 3e- + 3e+ -> 3H + 3Hbar + 6 gamma')
        print('Final channel',track.meta['result']['outcome'],'in',args.basis)
        print(json.dumps({k:data[k] for k in ('ledger','result','controls','checks')},indent=2,allow_nan=False))


if __name__=='__main__':
    try:
        main()
    except (ValueError,TypeError,KeyError,IndexError,OSError,RuntimeError,OverflowError,DecimalException) as exc:
        sys.exit('AXIOM   '+str(exc))
