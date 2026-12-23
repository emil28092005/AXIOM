"""Lightweight preview stream. Only AXM/AXK/AXQ contain restartable states."""
import base64
import csv
import json
import threading
from axiom import Cryo

def coords(points):
    return [[round(p.x,7),round(p.y,7),round(p.z,7)] for p in points]


def solid(s):
    return dict(pos=coords(s.centroid),box=s.box,beads=s.beads,T=s.temperature,traced=bool(s.traced),
                I=s.bragg,Q=s.q6,E=s.energy_K,P=s.pressure_MPa,radius=s.radius_A)


class Journal:
    def __init__(self,root):
        self.target=root/'frames'
        self.target.mkdir(exist_ok=True)
        self.lock=threading.Lock()
        self.seen=set()

    def write(self,phase,**data):
        line=json.dumps(data,allow_nan=False,separators=(',',':'))+'\n'
        with self.lock:
            path=self.target/f'{phase}.jsonl'
            # Stages are repeated from their start on a retry. The hold
            # stage continues at the last saved boundary instead.
            mode='a' if phase in self.seen or phase==4 else 'w'
            with path.open(mode) as fp:
                fp.write(line)
            self.seen.add(phase)

    def capture(self,gas,event):
        self.write(0,x=gas.state.time_s,n=gas.state.atoms,e=event.electron,p=event.proton,
                   energy=event.photon_eV,wavelength=event.wavelength_nm,total=gas.state.radiated_eV)

    def atoms(self,w):
        self.write(1,x=w.stats.time,n=len(w.pairs()),T=w.stats.temperature,heat=w.stats.heat,
                   cell=base64.b64encode(w.checkpoint()).decode('ascii'))

    def cluster(self,e):
        self.write(2,x=e.blocks,n=e.measured,E=e.block_K,mean=e.mean_K,error=e.sem_K,
                   pos=coords(e.example.centre),box=13.,distance=e.mean_distance)

    def motion(self,s,stage,drift):
        self.write(7,x=s.time,n=s.steps,stage=stage,pos=coords(s.position),box=s.box,T=s.temperature,
                   heat=s.heat,work=s.work,E=s.kinetic+s.potential,drift=drift,Q=s.q6,closest=s.closest)

    def sample(self,s,total):
        self.write(3,x=total,**solid(s))

    def search(self,index,stop,branches):
        summary=[]
        for b in branches:
            with Cryo.from_checkpoint(base64.b64decode(b['cell'])) as q:
                s=q.sample
                summary.append(dict(bath=b['temperature'],status=b['status'],first=b['first'],
                                    sweeps=b['log'][-1][0],avgI=b['log'][-1][2],avgQ=b['log'][-1][3],
                                    **solid(s)))
        self.write(4,x=stop,index=index,branches=summary)

    def resume_pressure(self,start):
        path=self.target.parent/'pressure.partial'
        self.source=base64.b64encode(start).decode('ascii')
        if not path.exists():
            return start,[]
        saved=json.loads(path.read_text())
        rows=saved['rows']
        if (saved['source']!=self.source or not 1<=len(rows)<=200 or len(rows)%10
                or len(rows)!=len(saved['frames'])):
            raise ValueError('Different source or incomplete pressure interval')
        state=base64.b64decode(saved['state'],validate=True)
        with Cryo.from_checkpoint(state) as q:
            s=q.sample
            if (s.temperature!=rows[-1][0] or s.beads!=rows[-1][1] or
                    abs(s.box-rows[-1][4])>1.e-10 or abs(s.q6-rows[-1][12])>1.e-10):
                raise ValueError('Pressure measurements and sample disagree')
        preview=self.target/'5.jsonl'
        preview.write_text(''.join(saved['frames']))
        self.seen.add(5)
        print(f'Resuming pressure at sweep {10*len(rows)}',flush=True)
        return state,rows

    def release(self,q,rows):
        total=len(rows)*10
        self.write(5,x=total,volume=rows[-1][5],**solid(q.sample))
        if total%100==0:
            progress=self.target.parent/'pressure.partial'
            tmp=progress.with_suffix('.partial.tmp')
            info=dict(source=self.source,rows=rows,
                      state=base64.b64encode(q.checkpoint()).decode('ascii'),
                      frames=(self.target/'5.jsonl').read_text().splitlines(keepends=True))
            tmp.write_text(json.dumps(info,allow_nan=False))
            tmp.replace(progress)
            print(f'Pressure {total}/2000',flush=True)

    def result(self,path,report):
        file='expanded.axq' if report.get('expanded') else 'crystal.axq'
        with Cryo.load(path/file) as q:
            row=solid(q.sample)
        row.update(verified=report['verified'],selected=report['selected'],
                   hot=report['checks']['mean_reheated_bragg'])
        if report.get('expanded'):
            row.update(volume=report['expanded']['molar_cm3'],rho=report['expanded']['density_kg_m3'],
                       bulk=report['expanded']['bulk_MPa'],speed=report['echo']['compression_speed_m_s'],
                       error=report['echo']['error_mm'])
            with (path/'echo-0.101325.csv').open() as fp:
                traces=[list(map(float,r)) for r in list(csv.reader(fp))[1:]]
            row['traces']=[list(series) for series in zip(*traces)]
        if (path/'peaks.csv').is_file():
            with (path/'peaks.csv').open() as fp:
                peaks={}
                for item in csv.DictReader(fp):
                    family=item['hkl']
                    peak=peaks.setdefault(family,dict(hkl=family,allowed=int(item['same_parity'])))
                    peak[item['sample']]=float(item['rattle_I'])
            row['peaks']=list(peaks.values())
        self.write(6,x=1,**row)
