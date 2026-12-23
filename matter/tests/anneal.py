"""End-to-end tests for automatic annealing, limit and reheating."""
from pathlib import Path
import tempfile
import sys
import subprocess
import json
import csv

root=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(root/d) for d in ('python','examples')]
from axiom import Cryo
from hold import scan


def check(value,why):
    if not value:
        raise ValueError(why)


def command(*args,code=0):
    proc=subprocess.run([sys.executable,'-B',str(root/'examples'/'forge.py'),*map(str,args)],
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,text=True)
    if proc.returncode!=code:
        raise ValueError(f'Exit {proc.returncode}, expected {code}: {proc.stdout}')


with tempfile.TemporaryDirectory() as tmp:
    base=Path(tmp)
    for opts in (('--grow',0),('--grow',49),('--seed',-1),('--seed',2**64),('--density','nan')):
        command(base/'bad',*opts,code=2)
        check(not (base/'bad').exists(),'Invalid arguments wrote a file')
    for seed,ok in [(3700414549,False),(7,True)]:
        path=base/f'выдержка {seed}'
        command(path,'--grow',1,'--seed',seed,'--verify',code=0 if ok else 2)
        report=json.loads((path/'summary.json').read_text())
        controller=report['bulk']['controller']
        check(controller==dict(cycles=1,limit=1,confirmed=ok,cold_sweeps=2800 if ok else 2300),
              'Wrong controller decision')
        check(report['bulk']['samples']['crystal']['fcc_signal']==ok,'Wrong FCC signal')
        with (path/'growth.csv').open() as fp:
            log=list(csv.DictReader(fp))
        check([r['decision'] for r in log]==['cool']*3+(['hold','confirmed'] if ok else ['limit']),
              'Missing decisions')
        with Cryo.load(path/'random.axq') as q:
            for t,n in [(60,250),(35,550),(27,1000),(21,500)]+([(21,500)] if ok else []):
                q.bath(t)
                q.step(n)
            start=q.checkpoint()
            check(start==(path/'crystal.axq').read_bytes(),'Coordinates were reset')
            q.bath(60)
            q.step(900)
            check(q.checkpoint()==(path/'heated.axq').read_bytes(),'Heating differs')
        result=base/f'ветви {seed}'
        hits=scan(start,result,(21,60),100,2)
        check(hits==([21] if ok else []),'Unexpected confirmation')
        check(hits==scan(start,result,(21,60),100,verify_only=True),'Saved summary mismatch')
        with (result/'holds.csv').open('a') as log:
            log.write('wrong summary\n')
        try:
            scan(start,result,(21,60),100,verify_only=True)
        except ValueError:
            pass
        else:
            raise ValueError('Damaged summary accepted')
print('Both paths, every decision, saved coordinates, hold windows and heating verified')
