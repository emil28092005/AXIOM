"""Check native trajectories, energy accounting, electronics and the display files."""
import csv
from math import isfinite
import os
from pathlib import Path
from random import Random
import struct
import subprocess
from tempfile import TemporaryDirectory
import unittest

from audit import run as verify_surface
from motion import Motion, Shot, Surface, maximum
from survey import extract
from table import BASES, HERE, RADII
from triad import BIN, H, ROW, internal, native_state

ROOT=HERE/'data'
PRESENT=[b for b in BASES if (ROOT/(b+'.bin')).exists()]
DRIVER=Path(os.environ.get('AXIOM_TRIAD_RT') or BIN/'triad-rt')


class Checks(unittest.TestCase):
    def test_surfaces(self):
        self.assertTrue(PRESENT)
        info=verify_surface(PRESENT)
        for basis in PRESENT:
            q=info[basis]
            self.assertLess(q['gradient_eV_A']['peak'],.003)
            self.assertLess(q['energy_eV']['interior']['peak'],.0005)
            self.assertLess(q['energy_eV']['taper']['peak'],.001)
            self.assertLess(q['density']['column']['peak'],.0005)
            self.assertLess(q['density']['integral']['peak'],.0005)
            self.assertTrue(.35<q['exchange_barrier_eV']<.55)
            self.assertTrue(.71<q['isolated']['r_A']<.78)

    @unittest.skipUnless(DRIVER.is_file(),'Build the Rattle executable for the independent check')
    def test_rattle(self):
        # Compare every knot, the actual cutoff transition, and off-mesh forces.
        random=Random(314)
        points=[(x,y) for i,x in enumerate(RADII) for y in RADII[i:]]
        points.extend((x,100.) for x in RADII)
        points.extend((random.uniform(.34,7),random.uniform(.34,7)) for _ in range(220))
        points.extend((.8,cut+d) for cut in (5.5,6.5) for d in (0.,-.0001,.0001))
        stream=b''.join(ROW.pack(*native_state((H,H,H,-x,0.,y,0.,0.,0.),0.,0,1))
                        for x,y in points)
        for basis in PRESENT:
            model=Surface(basis)
            task=subprocess.run([DRIVER],input=model.raw+stream,capture_output=True,timeout=30,check=True)
            self.assertEqual(len(task.stdout),ROW.size*len(points))
            self.assertLess(max(maximum(obs,model.scan(x,y)) for obs,(x,y) in
                zip(ROW.iter_unpack(task.stdout),points,strict=True)),2.e-10)
            # Verify refusal of fractional counts, invalid floating-point state
            # and truncated input, in particular the bootstrap counting code.
            for bad in ((10,1.25),(19,1.5),(19,0.),(0,float('nan')),(10,-1.)):
                a=list(ROW.unpack_from(stream))
                a[bad[0]]=bad[1]
                out=subprocess.run([DRIVER],input=model.raw+ROW.pack(*a),capture_output=True,timeout=10)
                self.assertGreater(out.returncode,0)
                self.assertEqual(out.stdout,b'')
            short=subprocess.run([DRIVER],input=model.raw+stream[:30],capture_output=True,timeout=10)
            self.assertEqual(short.returncode,1)

    def test_outcomes(self):
        for basis in PRESENT:
            f=Surface(basis)
            main=Motion.open(ROOT/basis)
            self.assertLess(max(main.verify(DRIVER.is_file()).values()),1.e-7)
            reverse=main.reversed('rust')
            self.assertEqual(reverse.meta['result']['outcome'],'free')
            self.assertLess(reverse.meta['return_max_position_A'],1.e-7)
            for e,d,a,t,out,low,high in [
                (1.8,0.,'HHH',100,'free',0.,0.),
                (1.8,0.,'HH',100,'free',0.,0.),
                (1.8,.5,'HHH',100,'12',1.60,5.),
                (1.8,-.5,'HHH',100,'23',1.60,5.),
                (.25,10.,'HHH',300,'12',.055,.100),
                (1.8,.5,'HDH',100,'23',1.,5.)]:
                shot=Shot(e,d,a)
                q=Motion.create(shot,f,t,engine='rust')
                info=q.meta['result']
                self.assertEqual(info['outcome'],out,(basis,e,d,a,info))
                self.assertLess(info['max_dE_eV'],1.e-6)
                self.assertLess(info['max_dP_eV_fs_A'],1.e-9)
                if out in ('12','23'):
                    j=0 if out=='12' else 1
                    start=round(info['confirmed_fs']*10)
                    self.assertTrue(low<=-info['internal_eV']<=high,(basis,e,d,a,info))
                    self.assertLess(abs(info['balance_eV']),1.e-6)
                    self.assertLess(max(abs(internal(r,j)-info['internal_eV'])
                                        for r in q.rows[start:]),1.e-6)

    def test_exports(self):
        from export3 import build
        for basis in PRESENT:
            q=Motion.open(ROOT/basis)
            scene=build(q)
            self.assertEqual(len(scene.doc['animations'][0]['channels']),3)
            self.assertEqual(scene.encode()[:4],b'glTF')
            with TemporaryDirectory() as folder:
                path=Path(folder)/'trajectory.ax3'
                raw=q.encode()
                path.write_bytes(raw)
                self.assertEqual(Motion.open(path).encode(),raw)
                bad=bytearray(raw)
                bad[len(bad)//2]^=1
                for b in [bad,raw[:-1],raw+b'\x00',raw[:7]]:
                    path.write_bytes(b)
                    with self.assertRaises(ValueError):Motion.open(path)

    def test_map(self):
        for basis in PRESENT:
            rows=extract(HERE/'results'/(basis+'-sweep.csv'),basis)
            mirror={'free':'free','12':'23','23':'12','pending':'pending'}
            for (b,a,e,d,h),row in rows.items():
                if a=='HH':
                    self.assertEqual(row['outcome'],'free')
                else:
                    m=rows[b,a,e,-d,h]
                    self.assertEqual(m['outcome'],mirror[row['outcome']])
                self.assertLess(abs(float(row['dE_eV'])),1.e-4)

    def test_wave(self):
        import sys
        sys.path.insert(0,str(HERE/'wave'))
        from reader import Wave
        for b in PRESENT:
            s=Surface(b)
            with (HERE/'results/wave.csv').open() as stream:
                rows={r['case']:r for r in csv.DictReader(stream) if r['basis']==b}
            # Verify the checkpoint as distributed. The second campaign
            # stopped after its first nine runs to limit machine load.
            from campaign import CASES
            expected=set(CASES)
            if b=='cc-pvtz' and 'fine' not in rows:
                expected=set(list(CASES)[:9])
            self.assertEqual(set(rows),expected)
            final={}
            for k in ('symmetric','primary','mirror','two','five','eight','twelve','sixteen'):
                w=Wave(ROOT/b/(k+'.axw'))
                self.assertEqual(w.source,s.crc)
                self.assertEqual(w.fs,88)
                self.assertLess(max(f.measures['edge'] for f in [w.frame(j) for j in range(w.count)]),1e-6)
                p=w.at(w.fs)
                for name in ('P12','P23'):
                    self.assertEqual(p.measures[name],float(rows[k][name]))
                final[k]=p
            self.assertLess(max(abs(i-j) for i,j in zip(final['primary'].left,final['mirror'].right,strict=True)),1e-9)
            self.assertLess(abs(sum(final['symmetric'].left)-sum(final['symmetric'].right)),1e-9)
            self.assertLess(abs(float(rows['primary']['Psum_10'])-float(rows['coarse']['Psum_10'])),1e-4)
            if b=='cc-pvdz':
                self.assertLess(abs(float(rows['primary']['Psum_10'])-float(rows['fine']['Psum_10'])),1e-4)
            self.assertLess(float(rows['primary']['reverse_L2']),1e-9)
            self.assertLess(float(rows['primary']['max_test_L2']),5e-10)

    def test_fine_cc_pvtz(self):
        with (HERE/'results/wave.csv').open() as stream:
            rows={r['case']:r for r in csv.DictReader(stream) if r['basis']=='cc-pvtz'}
        if 'fine' not in rows:
            self.skipTest('2048 x 2048 cc-pVTZ control not run in this checkpoint')
        self.assertEqual(len(rows),17)
        self.assertLess(abs(float(rows['primary']['Psum_10'])-float(rows['fine']['Psum_10'])),1e-4)


if __name__=='__main__':
    unittest.main(verbosity=2)
