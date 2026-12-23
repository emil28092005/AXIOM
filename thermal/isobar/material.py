"""Convert one or two sampled NpT states into an AXV for the Echo game."""
from argparse import ArgumentParser
import csv
import math
from pathlib import Path
import statistics
import struct
import sys
import zlib

from eos import liquid, M
from run import N, HEADER, RECORD, HERE, CONDITIONS, check
sys.path.insert(0,str(HERE.parent.parent/'layers'))
from inspect96 import isobaric_paths

MASS_G=2.*1.00782503223


def elastic(T,volumes):
    mean=statistics.fmean(volumes)
    variance=statistics.pvariance(volumes)
    check(len(volumes)>1 and variance>0.,'Need at least two distinct measured volumes')
    molar=mean*.602214076/N
    density=MASS_G*1000./molar
    kt=13.80649*T*mean/variance
    return dict(K_T_MPa=kt,c_T_m_s=math.sqrt(1.e6*kt/density),molar_cm3=molar)


def material(role,T,p,P,molar,bulk,mass,samples=0,sweeps=0,source='',stamp=''):
    check(0.<bulk<1.e4 and 0.<molar<1000.,'Unusable effective medium. Inspect volume fluctuations.')
    return dict(pressure_target_MPa=p,beads=P,runs=int(P>0),molar_cm3=molar,bulk_modulus_MPa=bulk,
                temperature_K=T,measured_sweeps=sweeps,observations=samples,model=role,
                molar_mass_g_mol=mass,start=source,crc32=stamp)


def read(path,letter):
    if path.is_dir():
        path=path/'isobar.axn'
    _,planes,info=isobaric_paths(path)
    blob=path.read_bytes()
    check(zlib.crc32(blob[:-4])==int.from_bytes(blob[-4:],'little'),'File changed during import')
    head=HEADER.unpack_from(blob)
    P=len(planes)
    T=info['temperature_K']
    p=info['pressure_MPa']
    check(head[2:6]==(P,T,p,int(info['sampling_seed'])) and head[10]==head[6]+head[7],
          'Changed pressure state')
    volumes=[x*y*z for i,_,_,_,_,x,y,z,*_ in RECORD.iter_unpack(
             memoryview(blob)[HEADER.size+24*N*P:-4]) if i>info['warmup_sweeps']]
    check(len(volumes)==info['production_sweeps']//10 and
          abs(statistics.fmean(volumes)-info['mean_volume_A3'])<1.e-9,'Volume mismatch')
    values=elastic(T,volumes)
    return material(letter,T,p,P,values['molar_cm3'],values['K_T_MPa'],MASS_G,len(volumes),
                    info['production_sweeps'],info['start'],'%08x'%int.from_bytes(blob[-4:],'little'))


def calibration(t,p):
    # The two labelled benchmarks refer strictly to the same liquid EOS.
    # No reference input is used for the sampled material(s).
    if not any((t,p)==(T,P) for _,T,P in CONDITIONS):
        return []
    r=liquid(t,p)
    return [material('EOS_'+label,t,p,0,1000./r['n_mol_L'],r['K_'+label+'_MPa'],M)
            for label in ('T','S')]


def rows(inputs,references=True):
    check(len(inputs) in (1,2),'Supply one or two completed NpT files')
    rows=[read(path,'AB'[j]) for j,path in enumerate(inputs)]
    conditions={(d['temperature_K'],d['pressure_target_MPa']) for d in rows}
    if references and len(conditions)==1:
        rows.extend(calibration(*next(iter(conditions))))
    return rows


def write(target,table):
    check(target.suffix.lower()=='.axv','Use a new AXV file')
    with target.open('x',newline='') as f:
        dest=csv.DictWriter(f,fieldnames=table[0].keys(),lineterminator='\n')
        dest.writeheader()
        dest.writerows(table)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('inputs',type=Path,nargs='+',help='First and optional second isobar.axn (or directory)')
    parser.add_argument('out',type=Path)
    parser.add_argument('--no-eos',action='store_true',help='Only sample estimates, no EOS controls')
    args=parser.parse_args()
    table=rows(args.inputs,not args.no_eos)
    write(args.out,table)
    for r in table:
        rho=r['molar_mass_g_mol']*1000./r['molar_cm3']
        bulk=r['bulk_modulus_MPa']
        c=math.sqrt(1.e6*bulk/rho)
        print('%s  %.5g K  %.6g MPa  %.3f kg/m3  K = %.3f MPa  c = %.2f m/s'%(
              r['model'],r['temperature_K'],r['pressure_target_MPa'],rho,bulk,c))
    print('A and B use volume fluctuations and a scalar isothermal compression model.'
          ' EOS_T and EOS_S, if present, are liquid references at fixed T and S, respectively.')


if __name__=='__main__':
    main()
