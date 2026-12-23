"""Independent replay, native cross checks, three-channel controls and damage tests."""
from copy import deepcopy
import json
import math
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

from audit_light import audit
import backend
from bridge import BASE,normalize,incoming,ledger,prepare_shot,realize
from controls import change,move_entrance,comparisons
from experiment import calculate,read,save
from forward import convert,propagate
from kinematics import (D,ME,MP,MH,BIND,Four,ONE,ZERO,X,Z,ORIGIN,Random,azimuth,check,
    cone,differential_bw,electron_angle,opal,pair,precise,proton_angle,
    times,total_bw,unit)
from motion import Motion,Shot,Surface,BASES
from triad import BIN

RT=Path(os.environ.get('AXIOM_LIGHT_RT') or BIN/'light-rt')
ATOMIC=Path(os.environ.get('AXIOM_TRIAD_RT') or BIN/'triad-rt')
DATA=BASE/'data'
IMPL=['rust']+(['rattle'] if RT.is_file() else [])


class PhotonTests(unittest.TestCase):
    def test_transfer(self):
        source=read(DATA/'primary.axl')
        self.assertEqual(source,prepare_shot(Shot(1.8,.5)))
        expected=Shot(1.8,.5).initial()
        for name in BASES:
            with self.subTest(basis=name),TemporaryDirectory(prefix='Двенадцать ') as tmp:
                dst=Path(tmp)/'Файлы'
                motion,report=calculate(source,name,engine='rust',verify=RT.is_file() and ATOMIC.is_file())
                self.assertEqual(motion.rows[0][:9],expected)
                self.assertEqual(motion.meta['result']['outcome'],'12')
                self.assertLess(motion.meta['result']['internal_eV'],-1.6)
                self.assertLess(abs(float(report['ledger']['transfer_delta_eV'])),1.e-7)
                self.assertLess(abs(float(report['ledger']['classical_drift_eV'])),1.e-8)
                self.assertLess(float(report['ledger']['peak']),1.e-45)
                save(dst,motion,report,True,True)
                self.assertEqual(read(dst),source)
                self.assertEqual(read(dst/'shot.ax3'),source)
                self.assertEqual(read(dst/'incoming.json'),source)
                self.assertEqual(Motion.open(dst).encode(),motion.encode())
                self.assertTrue(audit(dst)['entrance_binary64_exact'])
                rev=motion.reversed()
                self.assertLess(rev.meta['return_max_position_A'],1.e-7)
                self.assertEqual(rev.meta['photons'],source)
                self.assertEqual((dst/'shot.glb').read_bytes()[:4],b'glTF')
                self.assertEqual(len((dst/'nuclei.xyz').read_text().splitlines()),5005)

    @precise
    def test_photon_ledger(self):
        for i,w in enumerate(('2.16','2.3','2.4','2.5','2.65','2.94')):
            v=('0.01','.05','1','2.3','10','20')[i]
            spec=prepare_shot(Shot(.25,-5.),140+i,w,v,120)
            result,shot,start,captures=incoming(spec)
            self.assertEqual(shot,Shot(.25,-5.))
            self.assertEqual(start,shot.initial())
            self.assertEqual(len(captures),3)
            self.assertEqual(result.report['photons_in'],12)
            self.assertEqual(result.report['anti_atoms'],3)
            self.assertEqual(result.report['mass_energy_eV'],6*MH)
            self.assertLess(result.report['max_miss_A'],D('1e-40'))
            for engine in IMPL:backend.verify(result,engine)
            for event in result.events:
                if event['event']=='p':
                    self.assertEqual(event['opal_bin'],i)
                if event['event'] in ('H','Hbar'):
                    k=BIND+D(v)
                    self.assertLess(abs(event['photon_cm_eV']-k+k**2/(2*(MP+ME+D(v)))),D('1e-40'))

    def test_moves(self):
        for name,fs,offset,expected,lower,upper in [
          ('symmetric',100,'0','free',0,0),('symmetric',100,'.08','12',2,2.3),
          ('symmetric',100,'-.08','23',2,2.3),('middle',150,'-.03','23',2.1,2.5),
          ('slow',300,'.02','23',.32,.8),('slow',300,'.7','12',.07,.09),
          ('slow',300,'.2','free',0,0)]:
            base=read(DATA/(name+'.axl'))
            spec=move_entrance(base,offset)
            for a,b in zip(base['cells'],spec['cells'],strict=True):
                for particle in ('proton','electron'):
                    for key in ('g1','g2','cosine','azimuth'):
                        self.assertEqual(a[particle][key],b[particle][key])
            for basis in BASES:
                _,replay=realize(spec,Surface(basis),fs,engine='rust')
                q=replay.meta['result']
                self.assertEqual(q['outcome'],expected,(name,offset,basis,q))
                self.assertTrue(lower<=-(q['internal_eV'] or 0)<=upper)

    def test_rejected(self):
        src=read(DATA/'primary.axl')
        self.assertEqual(src['format'],'AXLI-1')
        self.assertEqual(set(src),{'cells','coast_fs','matter_frame','format'})
        self.assertTrue(all(set(cell)=={'proton','electron','photon_axis','anti_axis'}
                        for cell in src['cells']))
        miss=comparisons(src)
        self.assertLess(miss['aligned']['matter_A'],D('1e-45'))
        self.assertGreater(miss['offset']['matter_A'],D('.29'))
        self.assertGreater(miss['tilt']['matter_A'],1)
        with self.assertRaises(ValueError):propagate(change(src,2,'.3','electron'))
        for key,value in [('g1',['1','0','0','0']),('g2',['2','2','0','0']),
                          ('azimuth',[0,0]),('cosine','nan'),('cosine','0.61')]:
            d=deepcopy(src)
            d['cells'][1]['proton'][key]=value
            with self.assertRaises(ValueError):propagate(d)
        with self.assertRaises(ValueError):prepare_shot(Shot(atoms='DHH'))
        with self.assertRaises(ValueError):prepare_shot(Shot(),proton_gev='1.99')
        with self.assertRaises(ValueError):prepare_shot(Shot(),relative='61')
        with self.assertRaises(ValueError):incoming(move_entrance(src,'39'))
        for code in (1.,2.,3.,0.,4.,float('nan')):
            for engine in IMPL:
                rows=[(code,100.,100.,0.,0.,100.,-100.,0.,0.,0.,0.,1.,*([0.]*12))]
                self.assertEqual(backend.batch(rows,engine)[0][0],0.)
        if RT.is_file():
            status=subprocess.run([RT],input=bytes(12),capture_output=True,timeout=5)
            self.assertEqual(status.returncode,1)
            self.assertFalse(status.stdout)

    # A common non-axial boost tests non-opposed incident photons.
    @precise
    def test_general_frames(self):
        rng=Random(119)
        rows=[]
        expected=[]
        for i in range(128):
            mass=ME if i%2 else MP
            energy=mass*(1+D(1+i%13)/15)
            g=1+D(i%10)/11
            frame=Four(g,times(unit((D(1),D(-3),D(2))),(g*g-1).sqrt()))
            axis=cone(Z,D(i%19-9)/10,azimuth(rng))
            a=Four(energy,times(axis,energy))
            first=a.boost(frame)
            second=a.flip().boost(frame)
            x=D(i%15-7)/8
            one,two,scatter=pair(first,second,mass,x,azimuth(rng))
            rows.append(tuple(map(float,(1 if mass==ME else 2,*first.flat(),*second.flat(),
                                         *scatter,*([0]*12)))))
            expected.append(tuple(map(float,(*one.flat(),*two.flat(),2*energy,
                         (1-(mass/energy)**2).sqrt(),x,differential_bw(2*energy,x) if i%2 else 0))))
        for engine in IMPL:
            out=backend.batch(rows,engine)
            self.assertEqual(len(out),len(expected))
            for row,target in zip(out,expected,strict=True):
                self.assertIn(row[0],(1.,2.))
                for j,(a,b) in enumerate(zip(row[12:],target,strict=True)):
                    self.assertTrue(math.isclose(a,b,rel_tol=2.e-11,
                                    abs_tol=1.e-5 if j<9 else (1.e-11 if j<11 else 1.e-42)),
                                    (engine,j,a,b))

    def test_tamper(self):
        src=read(DATA/'primary.axl')
        with TemporaryDirectory() as temp:
            path=Path(temp)/'sample'
            motion,report=calculate(src,engine='rust')
            save(path,motion,report)
            record=path/'events.json'
            report['events'][2]['at'][1]='1'
            record.write_text(json.dumps(report))
            with self.assertRaises(ValueError):audit(path)
            header=path/'incoming.axl'
            data=bytearray(header.read_bytes())
            data[42]^=32
            header.write_bytes(data)
            with self.assertRaises(ValueError):read(header)
            motion.meta['photons']=normalize(change(src,2,'.01'))
            with self.assertRaises(ValueError):Motion(motion.meta,motion.rows)
            (path/'shot.ax3').write_bytes(motion.encode())
            with self.assertRaises(ValueError):Motion.open(path)

    def test_qed(self):
        self.assertEqual(total_bw(2*ME),0)
        self.assertEqual(differential_bw(ME,D('.5')),0)
        with self.assertRaises(ValueError):opal(2*MP)
        rng=Random(8)
        for i in range(8):
            w=ME*(D('2.06')+D(i)/2)
            n=240
            # Simpson rule over the complete CM angular range.
            value=sum((1 if j in (0,n) else 2 if j%2==0 else 4)*
                      differential_bw(w,D(2*j-n)/n) for j in range(n+1))*2/(3*n)
            self.assertLess(abs(value/total_bw(w)-1),D('.000015'))
            self.assertLess(abs(electron_angle(rng,w)),1)
            self.assertLess(abs(proton_angle(rng,D('2.59e9'))),D('.6'))


if __name__=='__main__':
    unittest.main()
