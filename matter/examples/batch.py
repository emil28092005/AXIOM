"""Run a fixed list of fresh seeds through the full creation command.

Each seed sets 8 capture streams, 8 neutral clouds and 1 bulk sample.
Keep the plan with all measurements, including unsuccessful trials.
For interrupted calculations rerun with the original plan and output path.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
import json
from pathlib import Path
import statistics
import subprocess
import sys
from hold import Cryo
from prepare import gas_seeds

HEAD=['trial','seed','max_rounds']
COLUMNS=HEAD+['exit','pairs','intervals','drift_eV','radiation_eV','rounds','branch_K',
              'first_hit','bragg_21','q6_21','reheated','bragg_4K','q6_4K','volume','rho',
              'bulk_MPa','echo_error_mm','verified']


def execute(out,trial,seed,cap,joined=False):
    dest=out/str(seed)
    code=out/f'{seed}.status'
    if code.exists():
        return
    cmd=[sys.executable,'-B',str(Path(__file__).with_name('create.py')),str(dest),
         '--jobs','3','--rounds',str(cap)]
    if (dest/'plan.json').exists():
        cmd+=['--resume']
    else:
        cmd+=['--seed',str(seed)]
        if not joined:
            cmd+=['--separate']
    with (out/f'{seed}.log').open('a') as log:
        proc=subprocess.run(cmd,stdout=log,stderr=subprocess.STDOUT)
    if proc.returncode not in (0,2):
        raise RuntimeError(f'Check {seed}.log, return code {proc.returncode}')
    code.write_text(str(proc.returncode)+'\n')
    print(f'Done {trial:2}   {seed}   exit {proc.returncode}',flush=True)


def report(out,trial,seed,cap,joined=False):
    folder=out/str(seed)
    plan=json.loads((folder/'plan.json').read_text())
    code=int((out/f'{seed}.status').read_text())
    if ((plan.get('handoff')=='centres')!=joined or plan['seed']!=seed or plan['cells']!=list(map(list,gas_seeds(seed)))
            or plan['source']!='charges' or not plan['echo']):
        raise ValueError(f'Unexpected trial setup {seed}')
    src=folder/'origin'
    info=json.loads((src/'summary.json').read_text())
    if (info['protons']!=64 or info['electrons']!=64 or info['photons']!=64
            or info['molecules']!=32 or info['bulk']['fcc_initial'] or
            info['bulk']['seed']!=seed or len(info['cell_intervals'])!=8):
        raise ValueError(f'Bad inventory {seed}')
    base=[trial,seed,cap,code,info['molecules'],sum(info['cell_intervals']),
          info['max_cell_isolated_drift_eV'],info['radiation_eV']]
    mat=folder/'material'
    if not mat.exists():
        if code!=2:
            raise ValueError(f'Missing outcome for {seed}')
        return base+[cap]+['']*(len(COLUMNS)-len(base)-2)+[0]
    result=json.loads((mat/'summary.json').read_text())
    decision=result['attempts'][-1] if result['attempts'] else {}
    selected=folder/result['selected']
    if (result['procedure']!=plan or len(result['attempts'])>cap
            or selected.read_bytes()!=(mat/'crystal.axq').read_bytes()):
        raise ValueError(f'Bad selection {seed}')
    with (mat/'release.csv').open() as fp:
        rows=list(csv.DictReader(fp))[-100:]
    if len(rows)!=100 or any(r['beads']!='256' or r['temperature_K']!='4.2' for r in rows):
        raise ValueError(f'Bad NPT schedule {seed}')
    i,q=(statistics.mean(float(r[k]) for r in rows) for k in ('bragg','q6'))
    stats=result['expanded']
    aux=result['checks']
    with Cryo.load(src/('joined.axq' if joined else 'random.axq')) as start:
        a=start.sample
    for name in ('crystal','expanded','heated'):
        with Cryo.load(mat/(name+'.axq')) as end:
            b=end.sample
            if (not b.traced or list(a.electron)!=list(b.electron) or list(a.proton)!=list(b.proton)
                    or end.config.seed!=seed or end.config.fcc):
                raise ValueError(f'Lost particle labels {seed}')
    return base+[len(result['attempts']),decision.get('temperature_K',''),decision.get('first_hit',''),
                 aux['bragg'],aux['q6'],aux['mean_reheated_bragg'],i,q,stats['molar_cm3'],
                 stats['density_kg_m3'],stats['bulk_MPa'],result['echo']['error_mm'],
                 int(result['verified'] and code==0 and min(i,q)>.35)]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('plan',type=Path)
    parser.add_argument('out',type=Path)
    parser.add_argument('--jobs',type=int,choices=range(1,9),default=2)
    parser.add_argument('--check',action='store_true')
    parser.add_argument('--joined',action='store_true',help='Use positions inherited from the eight cells')
    args=parser.parse_args()
    with args.plan.open() as fp:
        reader=csv.reader(fp)
        if next(reader)!=HEAD:
            parser.error('Different plan header')
        tasks=[tuple(map(int,r)) for r in reader]
    if (not tasks or len({t[1] for t in tasks})!=len(tasks) or
            any(not 0<=seed<1<<64 or not 1<=cap<=48 for _,seed,cap in tasks)):
        parser.error('Expected distinct seeds and a limit of 1..48')
    manifest=args.out/'plan.csv'
    if manifest.exists() and manifest.read_bytes()!=args.plan.read_bytes():
        parser.error('Plan changed')
    if not args.check:
        args.out.mkdir(parents=True,exist_ok=True)
        if not manifest.exists():
            manifest.write_bytes(args.plan.read_bytes())
        with ThreadPoolExecutor(args.jobs) as pool:
            list(pool.map(lambda task:execute(args.out,*task,joined=args.joined),tasks))
    data=[report(args.out,*task,joined=args.joined) for task in tasks]
    path=args.out/'outcomes.csv'
    if args.check:
        with path.open() as fp:
            if list(csv.reader(fp))!=[COLUMNS]+[list(map(str,r)) for r in data]:
                raise ValueError('Inconsistent saved outcomes')
    else:
        with path.open('w',newline='') as fp:
            csv.writer(fp,lineterminator='\n').writerows([COLUMNS,*data])
    print(f'{sum(r[-1] for r in data)} / {len(data)} verified')


if __name__=='__main__':
    main()
