"""Join eight gas/MD cells without resampling the molecular positions.

Classical dynamics here describes molecular centres with a heat bath and
a time-dependent box. Only positions and particle labels enter PIMC.
"""
import csv
import json
import math
from axiom import Motion

KB=8.617333262145e-5
DT=.25
TAU=80.
GAP=2.4
FIELDS=['time_fs','step','phase','box_A','temperature_K','kinetic_eV','potential_eV','work_eV',
        'heat_eV','balance_eV','drift_eV','min_A','q6','px','py','pz']


def joined(cells,gas,dest,density,beads,seed,journal=None):
    target=(32/density)**(1/3)
    with Motion(cells,gas,GAP) as m, (dest/'motion.csv').open('w',newline='') as fp, \
            (dest/'motion.xyz').open('w') as xyz:
        initial=m.frame
        box=initial.box
        writer=csv.writer(fp,lineterminator='\n')
        writer.writerow(FIELDS)
        peak=isolated=momentum=0.
        ref=initial.balance

        def record(stage):
            nonlocal peak,isolated,momentum,ref
            s=m.frame
            err=s.balance-initial.balance
            peak=max(peak,abs(err))
            if stage=='free':
                isolated=max(isolated,abs(s.balance-ref))
            else:
                ref=s.balance
            momentum=max(momentum,math.dist(initial.momentum,s.momentum))
            writer.writerow([s.time,s.steps,stage,s.box,s.temperature,s.kinetic,s.potential,
                             s.work,s.heat,s.balance,err,s.closest,s.q6,*s.momentum])
            L=s.box
            xyz.write(f'32\nLattice="{L} 0 0 0 {L} 0 0 0 {L}" Properties=species:S:1:pos:R:3:vel:R:3:protons:I:2 '
                      f'time_fs={s.time} role=H2_COM\n')
            for i,(p,v) in enumerate(zip(s.position,s.velocity)):
                xyz.write('X '+' '.join(str(x) for x in (*p,*v,s.proton[2*i],s.proton[2*i+1]))+'\n')
            if journal:
                journal.motion(s,stage,err)
            return s
        record('join')
        for i in range(260):
            if 20<=i<180:
                # Affine work is applied at fixed velocities every 5 fs.
                for j in range(5):
                    u=((i-20)*5+j+1)/800
                    m.resize(box+(target-box)*u*u*(3-2*u))
                    m.step(20,DT,60,TAU)
                last=record('compress')
            elif i<240:
                m.step(100,DT,60,TAU)
                last=record('bath' if i<20 else 'relax')
            else:
                m.step(100,DT)
                last=record('free')
        q=m.project(beads,60,seed)
        try:
            s=q.sample
            # Check every slice; path centroids are floating averages.
            distance=max(math.dist(p,x) for p,path in zip(last.position,q.paths()) for x in path)
            delta=abs(s.potential_K*KB*32-last.potential)
            if (distance>1e-10 or delta>1e-10 or momentum>1e-9 or
                    list(s.proton)!=list(last.proton) or list(s.electron)!=list(last.electron)):
                raise ValueError('Coordinates, energy or inventory changed during projection')
            details=dict(dt_fs=DT,steps=last.steps,gap_A=GAP,initial_box_A=box,final_box_A=last.box,
                         bath_K=60,tau_fs=TAU,duration_fs=last.time,isolated_fs=500,interval_fs=25,
                         initial_K=initial.temperature,final_K=last.temperature,heat_eV=last.heat,
                         work_eV=last.work,max_drift_eV=peak,max_free_drift_eV=isolated,
                         max_momentum_error_u_A_fs=momentum,projection_max_error_A=distance,
                         projection_potential_error_eV=delta)
            (dest/'motion.json').write_text(json.dumps(details,indent=2,allow_nan=False)+'\n')
            print(f'Joined molecular centres: {box:.4f} to {last.box:.4f} A, '
                  f'initial T={initial.temperature:.2f} K, final T={last.temperature:.2f} K\n'
                  f'Maximum 25 fs residual {peak:.3g} eV, isolated {isolated:.3g} eV, '
                  f'projection dU={delta:.3g} eV, dx={distance:.3g} A',flush=True)
            return q
        except BaseException:
            q.close()
            raise
