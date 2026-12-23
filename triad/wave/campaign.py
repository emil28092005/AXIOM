"""Run one-dimensional H3 quantum controls on the chosen Vulkan device."""
from argparse import ArgumentParser
import csv
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from reader import Wave,need

PROJECT=Path(__file__).resolve().parents[2]
BASES=('cc-pvdz','cc-pvtz')
# The demonstration uses the same packet in both electronic bases.
# 'steps' means integration steps per fs. Sampling does not change propagation.
CASES={
    'primary':dict(),
    'symmetric':dict(delay=0.),
    'mirror':dict(delay=-.5),
    'two':dict(delay=2.),
    'five':dict(delay=5.),
    'eight':dict(delay=8.),
    'twelve':dict(delay=12.),
    'sixteen':dict(delay=16.),
    'coarse':dict(substeps=50),
    'half':dict(substeps=200),
    'quarter':dict(substeps=400),
    'wider':dict(length=32.),
    'fine':dict(grid=2048,length=32.),
    'soft':dict(wall=.25),
    'hard':dict(wall=4.),
    'narrow':dict(sigma=.23),
    'broad':dict(sigma=.44),
}
FULL={'primary','symmetric','five'}
RETAIN={'primary','half'}


def matches(folder,table,case):
    w=Wave(folder)
    item=CASES[case]
    need(w.matches(table) and w.fs==88 and w.energy==1.8 and w.start==9.
         and w.sigma==item.get('sigma',.31) and w.n==item.get('grid',1024)
         and w.L==item.get('length',28.) and w.per_fs==item.get('substeps',100)
         and w.delay==item.get('delay',.5) and w.wall==item.get('wall',1.),'Wrong wave experiment')
    need(w.count==(177 if case in FULL else 45),'Wrong number of stored frames')
    if case in RETAIN:w.final_field()
    with (folder/'checks.csv').open() as f:
        d=next(csv.DictReader(f))
    out=w.frame(w.count-1)
    times=[w.frame(i) for i in range(w.count)]
    for key in ('P12','P23'):
        need(float(d[key])==out.measures[key],'Wrong final product weight')
    for key in ('wall','edge'):
        need(float(d['max_'+key])==max(s.measures[key] for s in times),'Wrong boundary probability')
    if case=='primary':
        need(d['reversed']==d['checked']=='1' and float(d['reverse_L2'])<1.e-9
             and float(d['max_test_L2'])<5.e-10,'Time reversal or cross-backend check')
    return w,d


def trial(root,basis,case,command):
    table=PROJECT/'triad/data'/(basis+'.bin')
    target=root/basis/case
    if not target.is_dir():
        target.parent.mkdir(exist_ok=True,parents=True)
        with TemporaryDirectory(dir=target.parent,prefix='running-') as name:
            path=Path(name)/'sample'
            args=[command,table,path,'--frames','4' if case in FULL else '1']
            for k,v in CASES[case].items():args+=['--'+k,str(v)]
            if case in RETAIN:args+=['--raw']
            if case=='primary':args+=['--reverse','--verify']
            print('Starting',basis,case,flush=True)
            subprocess.run(args,check=True)
            matches(path,table,case)
            path.rename(target)
    return matches(target,table,case)


def analyse(root,bases,selected):
    summary=[]
    for basis in bases:
        modes={}
        for case in selected:
            folder=root/basis/case
            w,d=matches(folder,PROJECT/'triad/data'/(basis+'.bin'),case)
            final=w.frame(w.count-1)
            modes[case]=final
            with (folder/'channels.csv').open() as f:
                gates=list(csv.DictReader(f))
            before=w.at(84).measures
            row={**dict(basis=basis,case=case,n=w.n,length_A=w.L,dt_fs=w.dt,delay_fs=w.delay,
                    sigma_A=w.sigma,wall=w.wall,fs=w.fs,n_levels=len(w.energies)),
                 **{k:float(v) for k,v in d.items()}}
            row.update(rest=final.measures['rest'],P12_prev=before['P12'],P23_prev=before['P23'])
            for k in (10,11,12):
                gate=next(t for t in gates if float(t['fs'])==w.fs and int(t['threshold_A'])==k)
                row['Psum_'+str(k)]=float(gate['P12'])+float(gate['P23'])
                if k==10:
                    row['negative_k_tapered']=float(gate['in12'])+float(gate['in23'])
                    row['positive_k_tapered']=float(gate['out12'])+float(gate['out23'])
            summary.append(row)
        if 'symmetric' in modes:
            z=modes['symmetric']
            need(max(abs(a-b) for a,b in zip(z.left,z.right,strict=True))<2.e-10,'Left/right symmetry')
        if 'mirror' in modes and 'primary' in modes:
            z,w=modes['primary'],modes['mirror']
            need(max(abs(a-b) for a,b in zip(z.left+z.right,w.right+w.left,strict=True))<2.e-10,
                 'Reciprocal delay')
    return summary


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('out',type=Path)
    parser.add_argument('--program',type=Path,default=PROJECT/'bin/axiom-wave')
    parser.add_argument('--basis',choices=BASES,nargs='+',default=list(BASES))
    parser.add_argument('--cases',choices=CASES,nargs='+',default=list(CASES))
    parser.add_argument('--analyse-only',action='store_true')
    a=parser.parse_args()
    if not a.analyse_only:
        for basis in a.basis:
            for case in a.cases:
                trial(a.out,basis,case,a.program.resolve(strict=True))
    summary=analyse(a.out,a.basis,a.cases)
    with (a.out/'wave.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=summary[0].keys(),lineterminator='\n')
        writer.writeheader()
        writer.writerows(summary)
    for d in summary:
        print(d['basis'],d['case'],f"P12+P23 {d['Psum_10']:.9f} edge {d['max_edge']:.2g}")


if __name__=='__main__':
    main()
