"""Small integration test, with a second implementation of both energy estimators."""
from dataclasses import replace
from pathlib import Path
import tempfile
import zlib
import subprocess
import sys
import time
from analyse import collect, compare, read_one, reference
from run import binary, validate, check, PROGRAM, SAMPLE, register

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'layers'))
SOURCE = SAMPLE/'layers/free'


def check_export(out, dst):
    import math
    from inspect96 import centroids, load, records, xyz
    from glb96 import arguments, build, parents
    from test_glb import decode

    box, paths, name, temperature, step = load(dst/'last.axt')
    row = records(dst/'run.csv')[-1]
    check(name=='NVT' and int(row['sweep'])==step, 'NVT state')
    ancestry = parents(SOURCE)
    for plane in (0, len(paths)):
        f = out/(dst.name+f'-{plane}.glb')
        scene = build(arguments([str(dst), str(f), '--slice', str(plane)]))
        m = scene.root['extras']['axiom']
        check(m['stage']=='NVT' and m['temperature_K']==temperature and m['slice']==plane
              and abs(m['number_density_A3']*math.prod(box)-96)<1.e-10, 'GLB thermodynamics')
        f.write_bytes(scene.encode())
        frames, times, tags = decode(f)
        check(times==[0] and len(tags)==96, 'Static GLB')
        points = paths[plane-1] if plane else centroids(paths)
        for tag, origin, r, p in zip(tags, ancestry, frames[0], points):
            check(all(tag[k]==v for k,v in origin.items()), 'Charge identity in GLB')
            check(all(abs(math.remainder(x-y,l))<1e-10 for x,y,l in zip(r,p,box)), 'NVT geometry')
        if not plane:
            for k in ('hcp','fcc'):
                check(sum(t['environment']==k for t in tags)==int(row[k]), 'Neighbourhood '+k)
            check(m['sequence']==row['pattern'], 'Stacking pattern')
    output = out/(dst.name+'.xyz')
    xyz(dst/'last.axt', output)
    with output.open() as stream:
        check(sum(1 for _ in stream)==98*(len(paths)+1), 'ExtXYZ path length')
    try:
        build(arguments([str(dst), str(f), '--slice', str(len(paths)+1)]))
    except ValueError:
        pass
    else:
        raise RuntimeError('Accepted out-of-range slice')



def cli(exe, task, dst, live=False):
    return [str(v) for v in (exe,SOURCE/(task.start+'.axp'),dst,task.T_K,task.n_A3,task.P,
                             task.warm,task.sweeps,task.seed)] + (['--watch'] if live else [])


def run(exe, base):
    for record in sorted((Path(__file__).parent/'view/data').glob('*-main-1')):
        check_export(base,record)
    jobs=register(base/'experiment')
    check(register(base/'experiment')==jobs and len(jobs)==66,'Schedule')
    check(len({t.seed for t in jobs})==66 and len(reference())==5,'Distinct streams and five reference points')
    results=[]
    for i,job in enumerate([jobs[3],jobs[4],jobs[6]]):
        task = replace(job,P=16,warm=10,sweeps=20)
        dst=base/job.name
        subprocess.run(cli(exe,task,dst,True),check=True,timeout=90,stdout=subprocess.DEVNULL)
        result=read_one((dst,task,True,True))
        results.append(result)
        check((dst/'source.axp').read_bytes()==(SOURCE/(task.start+'.axp')).read_bytes(),'Start')
        b=(dst/'monitor.axt').read_bytes()
        last=(dst/'run.csv').read_bytes().splitlines()[-1]
        check(b[:8]==b'AXTK0001' and b[64:68]==(30).to_bytes(4,'little') and b[64+2308:-4]==last+b'\n'
              and zlib.crc32(b[:-4])==int.from_bytes(b[-4:],'little'),'Monitor record')
        if not i:
            repeat=base/'Повтор 1'
            subprocess.run(cli(exe,task,repeat),check=True,timeout=90,stdout=subprocess.DEVNULL)
            check_export(base,repeat)
            for name in ('frames.axtv','last.axt','run.csv','radial.csv','parents.csv'):
                check((dst/name).read_bytes()==(repeat/name).read_bytes(),'Live progress perturbed sampling')
            # Reject tampered poses and a different temperature even when
            # the copied final paths still have an intact checksum.
            for f in ('frames.axtv','last.axt'):
                p=repeat/f
                data=p.read_bytes()
                p.write_bytes(data[:120]+bytes([data[120]^1])+data[121:])
                try:
                    validate(repeat,task)
                except ValueError:
                    pass
                else:
                    raise RuntimeError('Accepted tampered data')
                p.write_bytes(data)
            try:
                binary(repeat/'last.axt',replace(task,T_K=15.),True)
            except ValueError:
                pass
            else:
                raise RuntimeError('Accepted different temperature')
    _,groups,_=collect(results)
    check(len(groups)==3 and len(compare(groups))==2,'Group statistics')
    bad=base/'bad'
    for k,item in [(1,SOURCE/'12K.axp'),(2,dst),(3,'NaN'),(3,-1),(4,.1),(5,30),(6,2),(7,0),(8,0)]:
        cmd=cli(exe,task,bad)
        cmd[k]=str(item)
        child=subprocess.run(cmd,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=25)
        check(child.returncode==2 and not bad.exists(),f'Accepted invalid input {item}')
    dst=base/'cancel test'
    job=replace(jobs[4],P=16,warm=10,sweeps=110)
    process=subprocess.Popen(cli(exe,job,dst,True),stdout=subprocess.DEVNULL)
    try:
        until=time.monotonic()+15
        while not (dst/'monitor.axt').exists() and time.monotonic()<until:
            time.sleep(.025)
        while time.monotonic()<until:
            b=(dst/'monitor.axt').read_bytes()
            if int.from_bytes(b[64:68],'little')>=30:
                break
            time.sleep(.025)
        (dst/'cancel').touch()
        check(process.wait(timeout=15)==0 and (dst/'stopped').is_file() and not (dst/'run.csv').exists(),
              'Cancellation published a complete run')
    finally:
        if process.poll() is None:
            process.kill()
            process.wait()
    check((dst/'continue.axr').is_file(), 'No checkpoint to resume')
    frozen = (dst/'continue.axr').read_bytes()
    restored = base/'Вторая часть'
    subprocess.run([exe,'--resume',dst/'continue.axr',restored],
                   stdout=subprocess.DEVNULL,check=True,timeout=60)
    original = base/'Непрерывный опыт'
    subprocess.run(cli(exe,job,original),stdout=subprocess.DEVNULL,check=True,timeout=60)
    check(frozen==(dst/'continue.axr').read_bytes() and not (restored/'continue.axr').exists(),
          'Pause file management')
    check_export(base,restored)
    for f in ('last.axt','frames.axtv','radial.csv','run.csv','parents.csv'):
        check((original/f).read_bytes()==(restored/f).read_bytes(), 'Resume mismatch in '+f)
    for i,blob in enumerate((frozen[:-400],frozen[:40]+bytes([frozen[40]^8])+frozen[41:])):
        path = dst/f'broken{i}.axr'
        path.write_bytes(blob)
        job=subprocess.run([exe,'--resume',path,bad],stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=10)
        check(job.returncode==2 and not bad.exists(), 'Accepted broken checkpoint')
    (dst/'source.axp').write_bytes((SOURCE/'hot.axp').read_bytes())
    wrong=subprocess.run([exe,'--resume',dst/'continue.axr',bad],stdout=subprocess.PIPE,stderr=subprocess.PIPE,
                         timeout=10)
    check(wrong.returncode==2 and not bad.exists(), 'Accepted wrong source')
    print('Thermal fields, frames, two independent energy checks, progress, pause/resume, archive guards OK')


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as work:
        run(Path(sys.argv[1]).resolve() if len(sys.argv)>1 else PROGRAM,Path(work))
