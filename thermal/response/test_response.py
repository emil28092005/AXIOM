"""Exercise the compiled RPMD C ABI, recording integrity and both GLB arms."""
import ctypes
import math
from pathlib import Path
import struct
import sys
import tempfile
import zlib

from response96 import World,Info,Frame,Event,ROOT,N
from pulse96 import ancestry,stats,relative_stats
sys.path.insert(0,str(ROOT/'thermal'))
sys.path.insert(0,str(ROOT/'layers'))
from inspect96 import centroids,check,load
from glb96 import arguments,build
from test_glb import decode
from audit import directional

BASE=Path(__file__).resolve().parent.parent/'view/data'
SAMPLE=next((ROOT/k/'layers/free' for k in ('sample','samples') if (ROOT/k/'layers/free/4K.axp').is_file()))
MASS=2.*1.00782503223*103.64269652680505
KB=8.617333262145e-5
DT=KB/(2*MASS*12.03302473882789)


def rejects(func,*args):
    try:
        func(*args)
    except (ValueError,RuntimeError,FileNotFoundError):
        return
    raise AssertionError('Accepted invalid input')


def compare(p,q,limit=1e-10):
    check(math.dist(tuple(p),tuple(q))<limit, 'Coordinate mismatch')


def mean(vec):
    return [math.fsum(col)/len(vec) for col in zip(*map(tuple,vec))]


def verify_paths(world,arm):
    info=world.info()
    frame=world.read().arm[arm]
    paths,velocities=[],[]
    for k in range(info.beads):
        x,v=world.plane(arm,k+1)
        paths.append([tuple(p) for p in x])
        velocities.append([tuple(p) for p in v])
    c=centroids(paths)
    for p,r in zip(c,frame.position):
        compare(p,r)
    for p,r in zip(centroids(velocities),frame.velocity):
        compare(p,r)
    k=.5*MASS*math.fsum(u*u for row in velocities for v in row for u in v)/info.beads
    springs=.5*MASS*DT*(info.beads*info.initial_temperature_K)**2/info.beads*math.fsum(
        math.dist(u,v)**2 for row,nxt in zip(paths,paths[1:]+paths[:1]) for u,v in zip(row,nxt))
    check(abs(k-frame.kinetic_eV)<2.e-10 and abs(springs-frame.spring_eV)<2.e-10,'Extended energy')
    _,u=directional(paths,c,tuple(info.box),info.initial_temperature_K)
    check(abs(u-frame.potential_eV/(KB*N))<2.e-4,'Analytic potential cross-check')


def verify_movie(w,file,tmp):
    origin=ancestry(w.info())
    for arm in [0,1]:
        out=tmp/f'arm-{arm}.glb'
        args=arguments([str(file),str(out)]+([] if arm else ['--control']))
        scene=build(args)
        out.write_bytes(scene.encode())
        frames,times,tags=decode(out)
        d=scene.root['extras']['axiom']
        check(len(times)==len(frames)==d['frames']==w.info().elapsed_fs+1 and d['mode']=='response','GLB length')
        for tag,item in zip(tags,origin):
            check(all(tag[k]==v for k,v in item.items()),'GLB identity')
        for j,(at,row) in enumerate(zip(times,frames)):
            f=w.read(j)
            check(abs(at-j)<.0001 and f.work_eV==d['pair_work_eV'][j],'GLB timestamps and work')
            for p,q in zip(row,f.arm[arm].position):
                compare(p,q,3.e-6)


def exercise(tmp):
    check((ctypes.sizeof(Info),ctypes.sizeof(Event),ctypes.sizeof(Frame))==(1792,40,9296),'C ABI')
    a=BASE/'T165-main-1'
    demo=BASE/'response.axj'
    file=tmp/'Две копии.axj'
    with World(a,threads=3) as w,World(demo,threads=1) as demo_w:
        i=w.info()
        check(i.initial_temperature_K==16.5 and i.beads==128 and i.traced,'Input')
        check(ancestry(i)[21]['protons']==[42,48] and demo_w.info().input_crc32==i.input_crc32,'Provenance')
        f=demo_w.read()
        lab,rel=stats(f,21),relative_stats(f,21)
        compare(rel[:3],(1./30.,0.,0.))
        check(abs(rel[3]-1.6123662649341222)<1.e-10 and rel[-1]==28 and lab[-1]==24,
              'Centre-of-mass alignment')
        check(abs(rel[5]**2+math.hypot(*rel[:3])**2-lab[2]**2)<1.e-11,'Variance decomposition')
        f0=w.read()
        check(bytes(f0.arm[0])==bytes(f0.arm[1]),'Matched copies')
        compare(mean(f0.arm[0].velocity),(0,0,0))
        _,paths,*_=load(a/'last.axt')
        for p,q in zip(centroids(paths),f0.arm[0].position):
            compare(p,q)
        for op,values in [(w.advance,[0]),(w.advance,[2049]),(w.read,[1]),(w.event,[0]),
                          (w.plane,[0,129]),(w.reset,[0,2]),(w.reset,[1,3]),(w.kick,[0,(1,0,0)]),
                          (w.kick,[97,(1,0,0)]),(w.kick,[1,(2000,1,0)]),(w.kick,[22,(math.nan,0,0)])]:
            rejects(op,*values)
        check(bytes(w.read())==bytes(f0),'Invalid action mutated state')
        w.kick(22,(1000,0,0))
        f=w.read()
        expected=MASS*(f0.arm[1].velocity[21].x*.01+.5*.01**2)
        check(abs(f.work_eV-expected)<1.e-12 and expected<0.,'Impulse can remove energy')
        check(bytes(f.arm[0].position)==bytes(f.arm[1].position),'Impulse should not teleport')
        w.advance(10)
        w.save(file)
        rejects(w.save,file)
        with World(file,threads=2) as copy:
            w.advance(8)
            copy.advance(8)
            check(bytes(copy.read())==bytes(w.read())==bytes(demo_w.read(18)),'Replay or CPU mismatch')
            w.kick(23,(0,-500,0))
            copy.kick(23,(0,-500,0))
            copy.advance(6)
            w.advance(6)
            check(bytes(copy.read())==bytes(w.read()),'Two impulses after restore')
        f=w.read()
        compare(mean(f.arm[0].velocity),(0,0,0))
        compare(mean(f.arm[1].velocity),(.01/N,-.005/N,0.))
        x0=mean(f.arm[0].position)
        x1=mean(f.arm[1].position)
        compare([a-b for a,b in zip(x1,x0)],(.24/N,-.03/N,0.))
        check(max(abs(arm.residual_eV) for arm in f.arm)<.00010,'Energy drift')
        verify_paths(w,1)
        second=tmp/'both.axj'
        w.save(second)
        verify_movie(w,second,tmp)
        w.reset()
        check(bytes(w.read())==bytes(f0),'Reset')
        w.advance(4)
        check(bytes(w.read().arm[0])==bytes(w.read().arm[1]),'Free-motion control')
        check(demo_w.info().elapsed_fs==320,'Complete demo')
    rejects(w.read)
    for j in [0,30,512,30000,-20]:
        raw=bytearray(file.read_bytes())
        # A new valid CRC bypasses the checksum. Make the final velocity
        # inconsistent with the recorded centroid by a resolvable amount.
        if j==-20:
            struct.pack_into('<d',raw,len(raw)+j,.08)
        else:
            raw[j]^=1
        if j in (0,-20):
            struct.pack_into('<I',raw,len(raw)-4,zlib.crc32(raw[:-4]))
        target=tmp/'bad.axj'
        target.write_bytes(raw)
        rejects(World,target)
    for name,p in [('hot',16),('4K',256)]:
        with World(SAMPLE/(name+'.axp')) as w:
            check(w.info().beads==p,'Laboratory handoff')
    rejects(World,SAMPLE/'6K.axp')
    rejects(World,a,42,2,17)
    standalone=tmp/'individual.axt'
    standalone.write_bytes((a/'last.axt').read_bytes())
    with World(standalone,threads=1) as w:
        check(not w.info().traced,'Standalone sample must not invent parents')
        rejects(ancestry,w.info())
    (tmp/'parents.csv').write_text('not a parent table\n')
    rejects(World,standalone)
    print('Paired RPMD, charge labels, 1..4 threads, exact resume, momentum, analytic energy, GLB and guards OK')


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as folder:
        exercise(Path(folder))
