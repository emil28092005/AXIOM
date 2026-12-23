"""Make a playable para-H2 sample without a supplied lattice or seed selection.

Use a new folder or resume your previous run with --resume. After a
short initial quench, continue copies of the *same* unsuccessful
checkpoint under three different heat baths. Inspect all branches
at fixed intervals. The stopping decision is independent of CPU speed.
Every selected structure is subsequently checked at 21 K and heated
on a separate copy. A long run can be continued after a shutdown.
"""
import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
import csv
import fcntl
import json
from pathlib import Path
import secrets
import statistics
import sys
import tempfile

from forge import generate, to_millimetres
from prepare import gas_seeds
from journal import Journal
from peaks import catalog
from hold import Cryo, hold, scan, check, COLUMNS, FIELDS

TEMPS=(29,33,37)
LIMIT=24000
INTERVAL=1000


def document(path):
    return json.loads(path.read_text())


def atomic(path, value):
    with tempfile.NamedTemporaryFile('w',dir=path.parent,delete=False) as fp:
        json.dump(value,fp,allow_nan=False,indent=2)
        fp.write('\n')
    Path(fp.name).replace(path)


def encode(state):
    return base64.b64encode(state).decode('ascii')


def decode(value):
    return base64.b64decode(value,validate=True)


def branch(task):
    state,stop=task
    if state['status']!='missing':
        return state
    temp=state['temperature']
    with Cryo.from_checkpoint(decode(state['cell'])) as q:
        log=state['log']
        first,status=hold(q,temp,stop,log.append,len(log)*100)
        state.update(cell=encode(q.checkpoint()),first=first,status=status)
    return state


def publish(directory,initial,streams,stop):
    with tempfile.TemporaryDirectory(dir=directory.parent) as tmp:
        folder=Path(tmp)/'result'
        folder.mkdir()
        (folder/'start.axq').write_bytes(initial)
        rows=[FIELDS]
        for s in streams:
            t=s['temperature']
            (folder/f'{t}K.axq').write_bytes(decode(s['cell']))
            with (folder/f'{t}K.csv').open('w',newline='') as fp:
                csv.writer(fp,lineterminator='\n').writerows([COLUMNS,*s['log']])
            rows.append(check(initial,folder,t,stop))
        with (folder/'holds.csv').open('w',newline='') as fp:
            csv.writer(fp,lineterminator='\n').writerows(rows)
        atomic(folder/'end.json',dict(stop=stop,limit=LIMIT))
        folder.rename(directory)


def attempt(root,index,initial,jobs,journal):
    directory=root/f'round-{index:02d}'
    progress=directory.with_suffix('.partial')
    if not directory.exists():
        if progress.exists():
            cache=document(progress)
            if decode(cache['start'])!=initial:
                raise ValueError('Different start for partial round')
            streams=cache['streams']
            done=cache['done']
            if tuple(s['temperature'] for s in streams)!=TEMPS or not 0<=done<LIMIT or done%INTERVAL:
                raise ValueError('Inconsistent partial round')
        else:
            streams=[dict(cell=encode(initial),temperature=t,log=[],first=0,status='missing') for t in TEMPS]
            done=0
        with ThreadPoolExecutor(jobs) as pool:
            for stop in range(done+INTERVAL,LIMIT+1,INTERVAL):
                streams=list(pool.map(branch,[(s,stop) for s in streams]))
                journal.search(index,stop,streams)
                print(f'Round {index:02d}   {stop:5d}/{LIMIT}   '+'   '.join(
                    f"{s['temperature']} K {s['status']}" for s in streams),flush=True)
                if (any(s['status']=='confirmed' for s in streams) or stop==LIMIT
                        or all(s['status']=='lost' for s in streams)):
                    publish(directory,initial,streams,stop)
                    break
                atomic(progress,dict(start=encode(initial),done=stop,streams=streams))
    stop=document(directory/'end.json')['stop']
    if not INTERVAL<=stop<=LIMIT or stop%INTERVAL:
        raise ValueError('Invalid final interval')
    scan(initial,directory,TEMPS,stop,verify_only=True)
    progress.unlink(missing_ok=True)
    with (directory/'holds.csv').open() as fp:
        rows=list(csv.DictReader(fp))
    # Order tie-breakers are the same in serial and parallel operation.
    confirmed=[(int(r['first_hit']),int(r['temperature_K'])) for r in rows if r['status']=='confirmed']
    if confirmed:
        hit,temp=min(confirmed)
        return directory/f'{temp}K.axq',dict(round=index,temperature_K=temp,first_hit=hit,stop=stop)
    return directory/'33K.axq',dict(round=index,temperature_K=None,stop=stop)


def continue_motion(root,seed,journal):
    """Prepare a copy of AXK with the same fixed steps used by the motion editor.

    The external thermostat and volume programme start here. Resuming
    recalculates this short stage, with a byte check before reusing a branch.
    """
    from axiom import Motion

    def keep(filename, state):
        path=root/filename
        if not path.exists():
            state.save(path)
        elif state.checkpoint()!=path.read_bytes():
            raise ValueError(f'Cannot resume: {filename} differs from the original motion')

    with Motion.load(root/'input.axk') as m:
        start=m.frame
        target=(32/.0315)**(1/3)
        peak=0.
        def record(stage):
            nonlocal peak
            frame=m.frame
            err=frame.balance-start.balance
            peak=max(peak,abs(err))
            journal.motion(frame,stage,err)
        record('saved')
        while abs(target-m.frame.box)>1.e-10:
            box=m.frame.box
            m.resize(box+max(-.0125,min(.0125,target-box)))
            m.step(24,.25,21,60)
            record('compress' if target<box else 'expand')
        for _ in range(60):
            m.step(24,.25,21,60)
            record('relax')
        for _ in range(20):
            m.step(24,.25)
            record('free')
        end=m.frame
        keep('prepared.axk',m)
        with m.project(16,60,seed) as q:
            keep('input.axq',q)
        print(f'AXK t={start.time:.3f}...{end.time:.3f} fs. T={end.temperature:.3f} K, '
              f'box={end.box:.5f} A, max residual {peak:.3g} eV',flush=True)


def origins(root,settings,jobs,journal):
    if settings['source']=='checkpoint':
        if settings.get('handoff')=='motion':
            continue_motion(root,settings['seed'],journal)
        path=root/'input.axq'
        with Cryo.load(path) as q:
            if q.config.seed!=settings['seed']:
                raise ValueError('Different checkpoint')
            s=q.sample
            journal.sample(s,0)
            if min(s.bragg,s.q6)>.35:
                _,status=hold(q,21,100,lambda row:journal.sample(q.sample,row[0]))
                if status=='confirmed':
                    checked=root/'checked.axq'
                    if not checked.exists():
                        q.save(checked)
                    if checked.read_bytes()!=q.checkpoint():
                        raise ValueError('Conflicting checkpoint')
                    return checked,True
        return path,False
    base=root/'origin'
    if not base.exists():
        with tempfile.TemporaryDirectory(dir=root) as tmp:
            src=Path(tmp)/'origin'
            report=generate(src,jobs,settings['seed'],16,.0315,grow=1,plan=settings.get('cells'),journal=journal,
                            carry=settings.get('handoff')=='centres')
            src.rename(base)
    report=document(base/'summary.json')
    if settings.get('cells') and settings['cells']!=[[c['gas'],c['md']] for c in report['cell_seeds']]:
        raise ValueError('Different source streams')
    if (('motion' in report)!=(settings.get('handoff')=='centres') or
            report['bulk']['seed']!=settings['seed'] or report['photons']!=64 or
            report['max_cell_isolated_drift_eV']>=.005):
        raise ValueError('Unexpected hydrogen feed')
    return base/'crystal.axq',report['bulk']['controller']['confirmed']


def reheat(cell,out):
    with Cryo.load(cell) as q:
        a=q.sample
        q.bath(60)
        q.step(800)
        log=[]
        for i in range(10):
            q.step(10)
            sample=q.sample
            log.append((810+10*i,sample.bragg,sample.q6))
        with (out/'heating.csv').open('w',newline='') as fp:
            writer=csv.writer(fp,lineterminator='\n')
            writer.writerow(('sweeps','bragg','q6'))
            writer.writerows(log)
        q.save(out/'heated.axq')
        return dict(bragg=a.bragg,q6=a.q6,seed=q.config.seed,traced=bool(a.traced),
                    mean_reheated_bragg=statistics.mean(r[1] for r in log),
                    mean_reheated_q6=statistics.mean(r[2] for r in log))

def finish(root,settings,path,decisions,journal):
    target=root/'material'
    if not target.exists():
        with tempfile.TemporaryDirectory(dir=root) as tmp:
            out=Path(tmp)/'material'
            out.mkdir()
            (out/'crystal.axq').write_bytes(path.read_bytes())
            stats=reheat(path,out)
            report=dict(procedure=settings,selected=str(path.relative_to(root)),
                        attempts=decisions,checks=stats)
            if settings['echo']:
                to_millimetres(out,report,journal)
            valid=stats['mean_reheated_bragg']<.2
            if settings['echo']:
                state=report['expanded']
                valid=(valid and min(state['bragg'],state['q6'])>.35
                       and 19<state['molar_cm3']<25.5 and report['echo']['error_mm']<=.2)
            report['verified']=valid
            atomic(out/'summary.json',report)
            out.rename(target)
    result=document(target/'summary.json')
    if ((target/'crystal.axq').read_bytes()!=path.read_bytes() or
            result['selected']!=str(path.relative_to(root))):
        raise ValueError('Saved material disagrees with branch record')
    catalog(target)
    journal.result(target,result)
    (root/'pressure.partial').unlink(missing_ok=True)
    print(f'Selected {result["selected"]}. Reheated I111={result["checks"]["mean_reheated_bragg"]:.4f}')
    print('Microscopic sample:',target/'crystal.axq')
    if settings['echo']:
        print('At 4.2 K:',target/'expanded.axq')
        print('Wave material:',target/'medium.axv')
    if not result['verified']:
        print('Outside pressure, echo or heating thresholds. Measurements retained.',file=sys.stderr)
        return 2
    print('Material verified')
    return 0


def create(root,settings,rounds,jobs):
    print(f"Bulk seed {settings['seed']}, starting point {settings['source']}",flush=True)
    journal=Journal(root)
    path,ok=origins(root,settings,jobs,journal)
    decisions=[]
    for i in range(1,rounds+1):
        if ok:
            break
        with Cryo.load(path) as q:
            if i>1:
                # A failed round is followed by isochoric heating of
                # its middle-temperature endpoint. Retain the RNG state.
                q.bath(60)
                q.step(900)
            start=q.checkpoint()
        path,decision=attempt(root,i,start,jobs,journal)
        decisions.append(decision)
        ok=decision['temperature_K'] is not None
        atomic(root/'attempts.json',decisions)
    if not ok:
        print(f'No confirmed order in {rounds} rounds. Increase --rounds with --resume to continue.',
              file=sys.stderr)
        return 2
    return finish(root,settings,path,decisions,journal)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out',type=Path,help='Output directory, new unless resuming')
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--seed',type=int,help='One seed for captures, neutral clouds and bulk sampling')
    mode.add_argument('--from',dest='source',type=Path,help='Continue from classical motion (AXK) or a state with 8 to 64 slices (AXQ)')
    mode.add_argument('--resume',action='store_true',help='Continue from the latest complete interval')
    parser.add_argument('--rounds',type=int,default=6,help='Total search rounds (1..48)')
    parser.add_argument('--jobs',type=int,default=3,choices=range(1,9))
    parser.add_argument('--separate',action='store_true',help='Independent preparation with random bulk positions')
    parser.add_argument('--no-echo',action='store_true',help='Stop after order and heating checks')
    args=parser.parse_args()
    if not 1<=args.rounds<=48 or (args.seed is not None and not 0<=args.seed<1<<64):
        parser.error('Use 1..48 rounds and an unsigned 64-bit seed')
    root=args.out
    meta=root/'plan.json'
    if args.separate and (args.source or args.resume):
        parser.error('Use --separate only for a new run from charges')
    if args.resume:
        if not meta.is_file() or args.no_echo:
            parser.error('Use --resume only with an existing plan and no other startup options')
    else:
        if root.exists():
            parser.error('Use a new folder or --resume')
        cell=None
        seed=args.seed if args.seed is not None else secrets.randbits(32)
        handoff='independent' if args.separate else 'centres'
        if args.source:
            with args.source.open('rb') as fp:
                is_motion=fp.read(8)==b'AXKH0001'
            if is_motion:
                from axiom import Motion
                with Motion.load(args.source) as m:
                    seed=975
                    cell=m.checkpoint()
                handoff='motion'
            else:
                with Cryo.load(args.source) as q:
                    if q.config.beads not in (8,16,32,64):
                        parser.error('Please use 8 to 64 beads for an annealing run')
                    seed=q.config.seed
                    cell=q.checkpoint()
                handoff='checkpoint'
        root.mkdir(parents=True)
        if cell:
            (root/('input.axk' if handoff=='motion' else 'input.axq')).write_bytes(cell)
        atomic(meta,dict(format=1,seed=seed,echo=not args.no_echo,
                         cells=None if cell else gas_seeds(seed),
                         source='checkpoint' if cell else 'charges',
                         handoff=handoff,
                         temperatures_K=TEMPS,interval=INTERVAL,limit=LIMIT))
    with meta.open() as fp:
        try:
            fcntl.flock(fp,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError:
            parser.error('Another calculation is using this directory')
        settings=json.load(fp)
        if (settings.get('format')!=1 or settings['temperatures_K']!=list(TEMPS)
                or settings['interval']!=INTERVAL or settings['limit']!=LIMIT
                or settings.get('handoff') not in (None,'independent','centres','checkpoint','motion')
                or (settings.get('handoff')=='motion' and
                    (settings['source']!='checkpoint' or settings['seed']!=975))
                or settings['source'] not in ('charges','checkpoint')):
            parser.error('Incompatible search plan')
        return create(root,settings,args.rounds,args.jobs)


if __name__=='__main__':
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        print('Interrupted. Reopen this directory with --resume.',file=sys.stderr)
        sys.exit(130)
