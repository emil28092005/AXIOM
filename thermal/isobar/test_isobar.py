"""Short production-path tests of pressure, pause, recovery and dynamics."""
from dataclasses import replace
from pathlib import Path
import math
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from run import (PROGRAM,SAMPLE,HERE,N,HEADER,RECORD,register,checkpoint,check,binary)
from analyse import one,reference

sys.path.insert(0,str(HERE.parent.parent/'layers'))
sys.path.insert(0,str(HERE.parent/'response'))
from response96 import World,source_file


def reject(cmd):
    proc=subprocess.run(cmd,capture_output=True)
    check(proc.returncode==2 and b'NpT:' in proc.stderr, 'Uncaught input error '+str(cmd))


def reject_motion(path):
    try:
        with World(path):
            raise AssertionError('Opened incomplete or damaged pressure file')
    except (ValueError,RuntimeError):
        pass


def launch(exe,source,out,job):
    return [str(s) for s in (exe,source,out,job.T_K,job.p_MPa,job.P,job.warm,job.sweeps,job.seed)]


def compare(x,y):
    check({f.name:f.read_bytes() for f in x.iterdir()}==
          {f.name:f.read_bytes() for f in y.iterdir()},'Resume differed from uninterrupted run')


def thermo_test():
    from eos import liquid,derivatives,terms,TC,NC,R
    from run import CONDITIONS
    from math import isclose
    # Tabulated saturated liquid density (Table 13) and sound speeds,
    # rounded to 0.001 kg/m^3 and 0.1 m/s respectively.
    table=reference()
    velocities=[1256.9,1231.3,1210.4,1190.1,1168.5]
    for i,(tag,T,p) in enumerate(CONDITIONS):
        r=liquid(T,p)
        if i<5:
            check(abs(r['rho_kg_m3']-table[tag])<=.00051,'EOS density at saturation')
            check(abs(r['sound_m_s']-velocities[i])<=.051,'EOS speed at saturation')
        else:
            check(abs(r['rho_kg_m3']-76.0521752127)<1.e-7,'Dense 1 MPa root')
        n=r['n_mol_L']
        h=2.e-5
        def direct(t,a):
            delta=a/NC
            tau=TC/t
            def phi(x):
                return math.fsum(q[0] for q in terms(x,tau))
            return math.log(delta)+phi(delta)
        def pressure(t,a):
            return a*R*t/1000*(direct(t,a*(1+h))-direct(t,a*(1-h)))/(2*h)
        kt=(pressure(T,n*(1+h))-pressure(T,n*(1-h)))/(2*h)
        check(abs(pressure(T,n)-p)<1.e-6 and isclose(kt,r['K_T_MPa'],rel_tol=2.e-6),
              'Finite difference of the Helmholtz energy')
        check(r['K_T_MPa']<r['K_S_MPa'] and r['c_T_m_s']<r['sound_m_s'],'Different moduli')
    print('EOS: five table rows, compressed liquid and finite differences OK')


def export_scenes(directory,dst,job):
    from glb96 import arguments,build,parents
    from inspect96 import centroids,load,xyz
    from test_glb import decode

    file=directory/'isobar.axn'
    box,planes,stage,temperature,count=load(file)
    check(stage=='NPT' and count==job.warm+job.sweeps and temperature==job.T_K,'AXN configuration')
    for s in (0,job.P):
        target=dst/(job.name+str(s)+'.glb')
        args=arguments([str(file),str(target),'--slice',str(s)])
        scene=build(args)
        encoded=scene.encode()
        target.write_bytes(encoded)
        meta=scene.root['extras']['axiom']
        check(meta['stage']=='NPT' and meta['pressure_MPa']==job.p_MPa and meta['slice']==s and
              abs(meta['number_density_A3']*math.prod(box)-96)<1.e-10 and
              meta['instant_density_kg_m3']!=meta['density_kg_m3'],'Mean versus final density')
        check(build(arguments([str(directory),str(target),'--slice',str(s)])).encode()==encoded,
              'Static import from AXN or directory')
        frames,times,tags=decode(target)
        check(times==[0] and len(tags)==96,'GLB frame')
        points=planes[s-1] if s else centroids(planes)
        for tag,origin,xyz1,p in zip(tags,parents(directory),frames[0],points):
            check(all(tag[k]==v for k,v in origin.items()),'GLB parent')
            check(all(abs(math.remainder(x-y,l))<1.e-10 for x,y,l in zip(xyz1,p,box)),'GLB position')
    output=dst/(job.name+'.xyz')
    xyz(file,output)
    check(len(output.read_text().splitlines())==98*(job.P+1),'ExtXYZ slice count')


def exercise(exe,root):
    thermo_test()
    sample=SAMPLE/'layers/free'
    schedule=register(root)
    check(schedule==register(root) and len(schedule)==66 and len({j.seed for j in schedule})==66,
          'Study schedule')
    check((root/'plan.csv').read_bytes()==(HERE/'results/plan.csv').read_bytes() and
          len(reference())==5,'Different registered plan or references')
    hot=replace(schedule[5],warm=20,sweeps=60,P=16)
    cold=replace(schedule[4],warm=20,sweeps=60,P=16)
    for job in (cold,hot):
        path=sample/(job.start+'.axp')
        out=root/job.name
        subprocess.run(launch(exe,path,out,job),check=True)
        record,diff=one(out,job,path,True)
        check(record['samples']==6 and 0<record['accept']<1 and max(diff)<2.e-3,
              'Bad pressure sampling')
        export_scenes(out,root,job)
        header,paths,frames=binary(out/'isobar.axn',job,path)
        check(len(frames)==9*RECORD.size and RECORD.unpack_from(frames)[10]<1.e-16,
              'Initial path should start at its centroid')
        data=path.read_bytes()
        P=struct.unpack_from('<I',data,12)[0]
        origin=struct.unpack_from('<'+'d'*(P*3*N),data,120)
        coords=RECORD.unpack_from(frames)[14:]
        check(max(abs(x-sum(origin[i::3*N])/P) for i,x in enumerate(coords))<1.e-6,
              'Start does not use native centroids')
        check(source_file(out)==out/'isobar.axn','Source lookup')
        with World(out,seed=12,threads=1) as w:
            info=w.info()
            check(info.traced and info.beads==job.P and info.input_crc32==int(record['crc32'],16),
                  'Source and parents in motion')
            check(tuple(info.box)==header[12:15],'Simulation changed cell')
            frame=RECORD.unpack_from(frames,len(frames)-RECORD.size)
            for i,xyz in enumerate(w.read(0).arm[0].position):
                check(math.dist(tuple(xyz),frame[14+i*3:17+i*3])<2.e-6,'Input centroid changed')
            w.advance(3)
            check(bytes(w.read().arm[0])==bytes(w.read().arm[1]),'Matched copies')
    test=root/('.'+hot.name+'-pause')/'result'
    path=sample/'hot.axp'
    proc=subprocess.Popen(launch(exe,path,test,hot)+['--watch'])
    try:
        end=time.monotonic()+15
        while not (test/'isobar.axn').is_file():
            check(time.monotonic()<end and proc.poll() is None,'Missing first snapshot')
            time.sleep(.005)
        (test/'cancel').touch()
        check(proc.wait(timeout=45)==0 and (test/'stopped').is_file(),'Did not pause')
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
    step,saved=checkpoint(root,hot,path)
    check(saved==test/'isobar.axn' and 0<step<hot.warm+hot.sweeps,'No valid checkpoint')
    check(checkpoint(root,replace(hot,seed=1),path)==(0,None),'Reused different stream')
    reject_motion(saved)
    for src,name in [(saved,'resume'),(out/'isobar.axn','copy')]:
        subprocess.run([exe,'--resume',src,root/name],check=True)
        compare(root/name,out)
    reject([exe,'--resume',saved,out])
    reject(launch(exe,sample/'6K.axp',root/'wrong',hot))
    for job in [replace(hot,p_MPa=-1),replace(hot,p_MPa=float('nan')),replace(hot,P=48),
                replace(hot,warm=13),replace(hot,T_K=23.),replace(hot,sweeps=0),replace(hot,seed=0)]:
        reject(launch(exe,path,root/'wrong',job))
    b=out/'isobar.axn'
    end=HEADER.size+N*hot.P*24
    for i,fmt,value in [(12,'I',256),(16,'d',float('nan')),(56,'I',120),(64,'d',9.),
                         (HEADER.size+8,'d',float('inf')),(end+12,'I',97),(end+RECORD.size,'I',90),
                         (end+92,'f',float('nan')),(-8,'f',99.),(None,None,None)]:
        tmp=root/'invalid.axn'
        raw=bytearray(b.read_bytes())
        if i is not None:
            struct.pack_into('<'+fmt,raw,i,value)
            struct.pack_into('<I',raw,len(raw)-4,zlib.crc32(raw[:-4]))
        else:
            raw[-1]^=1
        tmp.write_bytes(raw)
        reject([exe,'--resume',tmp,root/'wrong'])
        reject_motion(tmp)
    print('NpT: both native starts, analytic U/K/p, deterministic resume, CRC, guards and RPMD OK')


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as folder:
        exercise(Path(sys.argv[1]) if len(sys.argv)>1 else PROGRAM,Path(folder))
