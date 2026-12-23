"""Shared-library, open-space, flight recording and transfer checks."""
import csv
from pathlib import Path
from fractions import Fraction
from math import dist, exp
import shutil
import struct
import subprocess
import sys
import tempfile
from zlib import crc32
from vacuum96 import DEMO,PROJECT,HERE,World,Plan,Frame,Info,c,N
from read import Recording,check,graph,STATE
from paths import read_paths,centres,PLANE,PROGRAM
from certificate import Bound,exponential,sqrt_pi,Q,Z


def fails(fn,*args):
    try:
        fn(*args)
    except (ValueError,TypeError,RuntimeError,FileNotFoundError):
        return
    raise AssertionError('Invalid input accepted')


def cpp(directory,program):
    def run(*cmd,ok=True):
        job=subprocess.run([program,*map(str,cmd)],capture_output=True)
        check((job.returncode==0)==ok,str(cmd)+' '+job.stderr.decode())
    f=HERE/'data/demo-cool.axu'
    src=Recording(f)
    start=directory/'relax'
    run('sample',f,start,10000,4.2,16,30,777)
    path=start/'paths.axz'
    run('sample',f,start,10000,4.2,16,30,777,ok=False)
    run('sample',f,directory/'bad',10001,4.2,16,10,7,ok=False)
    (crc,t,p,n,T,s),rows=read_paths(path)
    check((crc,t,p,n,T,s)==(crc32(src.blob[:-4]),10000,16,30,4.2,777),'Free path header')
    r=centres(rows)
    check(dist(r[3],src.frame(10000).r[3])<3.,'Free initial positions')
    with (start/'sample.csv').open() as stream:
        samples=list(csv.DictReader(stream))
    check(len(samples)==4 and float(samples[0]['spread_A'])<1.e-10 and
          .05<float(samples[-1]['spread_A'])<3,'Packet width was not released')
    for i,workers in enumerate((1,3)):
        run('motion',path,directory/str(i),80,2,workers,912,23,1000,0,0)
    a=(directory/'0/motion.axy').read_bytes()
    check(a==(directory/'1/motion.axy').read_bytes(),'Thread-dependent motion')
    check(a[:8]==b'AXVY0001' and crc32(a[:-4])==struct.unpack('<I',a[-4:])[0] and
          len(a)==88+2*(9+16)*PLANE.size,'Open trajectory record')
    center=PLANE.unpack_from(a,84)
    check(max(abs(x-y) for x,y in zip(center,(z for v in r for z in v)))<1.e-12,'RPMD input')
    with (directory/'0/motion.csv').open() as stream:
        obs=list(csv.DictReader(stream))
    check(len(obs)==9 and max(abs(float(j['residual_eV'])) for j in obs)<1.e-4,'Unstable motion')
    from openmotion import Trajectory
    from test_glb import decode
    motion=Trajectory(directory/'0')
    check((motion.count,motion.target,motion.kick)==(9,23,(1000.,0.,0.)),'AXY motion')
    fails(motion.match,HERE/'data/demo-fast.axu')
    out=directory/'quantum.glb'
    subprocess.run([sys.executable,'-B',PROJECT/'layers/glb96.py',motion.path,out,'--packet',f],check=True)
    pos,times,tags=decode(out)
    check(tags[22]['targeted'] and tags[22]['electrons']==list(src.e[44:46]),'RPMD GLB labels')
    for f,row,t in zip(motion.frames(),pos,times,strict=True):
        check(abs(f.t-t)<1.e-4 and max(map(dist,f.r,row))<2.e-6,'RPMD GLB positions')
    bad=directory/'broken.axy'
    bad.write_bytes(a[:-3])
    fails(Trajectory,bad)
    bad=directory/'bad.axz'
    bad.write_bytes(path.read_bytes()[:-2])
    run('motion',bad,directory/'corrupt',10,1,1,1,ok=False)


def test(folder):
    check((c.sizeof(Info),c.sizeof(Frame))==(1768,4760),'ABI size')
    for plan in [Plan(sigma=float('nan')),Plan(first_tau=-1),Plan(release=12),Plan(substeps=3)]:
        fails(World,DEMO,plan)
    unknown=folder/'missing'
    fails(World,unknown)
    with World() as q:
        check(q.info.plan.release_fs==10000,'Plan')
        fails(q.frame,1)
        fails(q.frame,20)
        fails(q.advance,0)
        fails(q.advance,21)
        fails(q.advance,200020)
        fails(q.kick,1,(0.,0.,0.))
        fails(q.kick,0,(0.,0.,1000.))
        fails(q.kick,97,(0.,0.,1000.))
        fails(q.kick,2,(0.,0.,3001.))
        fails(q.kick,2,(0.,0.,float('nan')))
        fails(q.pair,-1)
        check(q.pair(4.4)[0]<0 and q.pair(200.)[0]<0,'Lost long distance attraction')
        initial=q.frame()
        check(abs(initial.energy/N-576.149840805453)<1.e-6,'Initial energy')
        q.kick(1,(20,-80,33))
        q.kick(1,(-23,50,12))
        q.advance(100)
        control=q.frame()
        check(control.heat_K<0 and dist(control.drift,initial.drift)>0,'Kick effects')
        q.kick(3,(100,222,333))
        q.advance(600)
        a=folder/'полёт.axu'
        b=folder/'continued.axu'
        q.save(a)
        fails(q.save,a)
        fails(q.save,folder/'other.txt')
        fails(q.trim,720)
        kept=q.frame()
        q.trim(100)
        check(bytes(control)==bytes(q.frame()),'Undo event')
        q.kick(3,(100,222,333))
        q.advance(600)
        check(bytes(q.frame())==bytes(kept),'Branch reproduction')
        q.save(b)
        check(a.read_bytes()==b.read_bytes(),'Archive is nondeterministic')
        with World(a) as r:
            r.replay()
            check(bytes(r.frame())==bytes(q.frame()),'Restored state differs')
            q.advance(100)
            r.advance(100)
            check(bytes(r.frame())==bytes(q.frame()),'Continuation differs')
            r.trim(0)
            check(bytes(r.frame())==bytes(initial),'Undo initial two impulses')
        raw=Recording(a)
        check(raw.hits==3 and raw.frame(700).r==tuple(map(tuple,kept.position)),'Independent AXU reader')
        bad=folder/'corrupt.axu'
        for off,fmt,value in [(8,'<d',float('nan')),(8+32,'<I',21),(8+40,'<I',0),
                              (raw.records+4,'<I',0),(raw.offset,'<d',float('nan')),
                              (raw.offset+STATE.size-8,'<d',10.)]:
            data=bytearray(raw.blob)
            struct.pack_into(fmt,data,off,value)
            struct.pack_into('<I',data,len(data)-4,crc32(data[:-4]))
            bad.write_bytes(data)
            fails(World,bad)
        bad.write_bytes(raw.blob[:-1]+bytes([raw.blob[-1]^16]))
        fails(World,bad)
        fails(Recording,bad)
        q.trim(0)
        q.advance(600)
        with World(HERE/'data/demo-cool.axu') as d:
            check(bytes(q.frame())==bytes(d.frame(600)),'Captured motion mismatch')
            check(bytes(q.info)[40:]==bytes(d.info)[40:],'Captured parents mismatch')
            check(d.frame(10000).outer==24 and d.frame().largest==96,'Demo structure')
            release=d.frame(10000)
            d.trim(10000)
            d.kick(release.outer,release.radial(release.outer,1200))
            d.advance(2000)
            with World(HERE/'data/demo-fast.axu') as hit:
                check(bytes(d.frame())==bytes(hit.frame(12000)) and hit.frame().largest==95,'Impact')
            release=Recording(HERE/'data/demo-cool.axu').frame(10000)
            check(graph(release.r,4.8)==[96],'Contact network')
            upper=Bound(100).measure(release)[3]
            check(-8<upper<-7 and upper>d.frame(10000).energy/N,'Energy bound')
        for x in ('-1.713','0','.12','7','150'):
            lo,hi=exponential(Fraction(x))
            check(0<=lo<=hi and abs(float((hi+lo)/(2*Q))-exp(-float(x)))<1.e-14,'Exponential interval')
        lo,hi=sqrt_pi()
        check(1.7724538<lo/Z<=hi/Z<1.7724539,'Pi interval')
        import_path=folder/'input-only'
        shutil.copytree(DEMO/'input',import_path/'input',ignore=shutil.ignore_patterns('*.axq'))
        with World(import_path) as x:
            check(bytes(x.frame())==bytes(initial),'Dependency on a periodic AXQ')
        (import_path/'input/1/origin/feed/emission.csv').write_text('invalid\n')
        fails(World,import_path)
    fails(q.frame)
    cli=folder/'branch'
    subprocess.run([sys.executable,'-B',HERE/'flight.py',a,cli,'--trim','100','--fs','400',
                    '--edge','200','1000','--hit','200','5','700','0','0','--verify','--xyz'],check=True,
                   stdout=subprocess.DEVNULL)
    with World(cli) as z:
        check(z.info.hits==4 and z.hit(3).molecule==5 and z.frame().time_fs==400,'CLI')
        check(len((cli/'vacuum.xyz').read_text().splitlines())==21*98,'XYZ')
    sys.path.insert(0,str(PROJECT/'layers'))
    from test_glb import decode
    out=folder/'movie.glb'
    subprocess.run([sys.executable,'-B',PROJECT/'layers/glb96.py',cli,out],check=True)
    pos,times,tags=decode(out)
    ref=Recording(cli/'vacuum.axu')
    check(tags[4]['targeted'] and tags[4]['protons']==list(ref.p[8:10]),'GLB target')
    for f,row,t in zip(ref.frames(),pos,times,strict=True):
        check(abs(f.t-t)<1.e-4 and max(map(dist,f.r,row))<2.e-6,'GLB positions')


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as name:
        test(Path(name))
        cpp(Path(name),Path(sys.argv[1]) if len(sys.argv)>1 else PROGRAM)
        print('Vacuum provenance, energy, flight, impacts, saves, GLB, open PIMC and RPMD OK')
