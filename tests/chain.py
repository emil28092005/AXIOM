"""Check the material across package boundaries without redoing the long NPT run."""
import csv
import json
import math
from pathlib import Path
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(root/'matter'/name) for name in ('python','examples')]
from axiom import World, Cryo
from isotherm import statistics_for, medium, FIELDS
from report import measurements
from echo import arrival, locate, RADIUS, DX, DT

folder=root/'sample'/'matter'


def table(file):
    with (folder/file).open() as fp:
        return list(csv.DictReader(fp))


def numeric(file):
    with (folder/file).open() as fp:
        r=csv.reader(fp)
        next(r)
        return [list(map(float,row)) for row in r]


def close(a,b):
    if not math.isclose(float(a),float(b),rel_tol=1.e-10,abs_tol=1.e-11):
        raise ValueError(f'Values differ: {a} versus {b}')


def check(valid,msg):
    if not valid:
        raise ValueError(msg)


facts=json.loads((folder/'journey.json').read_text())
emissions=table('feed/emission.csv')
by_id={int(r['proton']):int(r['electron']) for r in emissions}
check(len(emissions)==64 and set(by_id)==set(by_id.values())==set(range(1,65)),'Particle inventory')
close(sum(float(r['photon_eV']) for r in emissions),facts['radiation_eV'])
cells=table('feed/cells.csv')
close(sum(float(r['heat_eV']) for r in cells),facts['thermal_exchange_eV'])
ids=[]
for i in range(8):
    with World.load(folder/f'feed/{i}.axm') as w:
        close(w.stats.time,830.)
        check(len(w.pairs())==4,'Incomplete source')
        ids.extend(i*8+s for pair in w.pairs() for s in (pair.first,pair.second))
lineage=table('feed/lineage.csv')
check(ids==[int(r['proton_'+side]) for r in lineage for side in ('a','b')],'Bond list changed')
parents=[by_id[a] for a in ids]
check(parents==[int(r['captured_electron_'+side]) for r in lineage for side in ('a','b')],'Event changed')
for name in ['random','crystal','crystal64','heated','after-game','expanded','after-game256']:
    with Cryo.load(folder/(name+'.axq')) as q:
        s=q.sample
        check(list(s.proton)==ids and list(s.electron)==parents,f'Lost identities in {name}')
        if name=='expanded':
            close(s.bragg,facts['expanded']['bragg'])
        if name.startswith('after-game'):
            check(s.temperature==60. and s.bragg<.2, 'Missing response to heating')
for source,copy in [('crystal64.axq','source.axq'),('crystal.axq','crystal.axq'),('isotherm.csv','isotherm.axv')]:
    target = folder/copy if source=='crystal64.axq' else root/'ports/godot/project'/copy
    check((folder/source).read_bytes()==target.read_bytes(),'Out-of-sync reference '+source)

# Recompute the means and within/between-batch variances from all raw records.
meta=json.loads((folder/'study.json').read_text())
for row in table('volume-replicas.csv'):
    p=float(row['pressure_target_MPa'])
    data=numeric(f"chains/{p:g}-{row['beads']}-{row['seed']}.csv")
    check(len(data)==meta['measurements'],'Missing pressure batches')
    for i,r in enumerate(data):
        check(r[:4]==[4.2,float(row['beads']),p,(i+1)*10],'Wrong NPT segment')
    for field,v in zip(FIELDS,statistics_for(data)):
        close(row[field],v)
summary=measurements(folder)
check(len(summary)==7,'Missing pressure points')
for row in table('comparison.csv'):
    ref=summary[float(row['pressure_MPa']),int(row['beads'])]
    for key in row:
        close(row[key],ref[key])
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/'short.axv'
    medium(numeric('release.csv'),path)
    state=table(path)[0]
for k,v in state.items():
    close(v,table('medium.axv')[0][k])
close(state['molar_cm3'],facts['expanded']['molar_cm3'])
close(state['bulk_modulus_MPa'],facts['expanded']['bulk_MPa'])
speed=math.sqrt(float(state['bulk_modulus_MPa'])*1.e6/facts['expanded']['density_kg_m3'])
close(speed,facts['echo']['compression_speed_m_s'])
traces=table('echo.csv')
dt=float(traces[0]['time_us'])
close(dt,max(.34*1000*DX/speed,min(DT,.61*1000*DX/speed)))
for i,record in enumerate(traces,1):
    close(i*dt,record['time_us'])
ranges=[RADIUS+arrival([float(r[k+'_Pa']) for r in traces])*speed*.001*dt/(2*DX) for k in 'ABC']
close(math.dist(locate(ranges),(125,85))*DX,facts['echo']['error_mm'])
print('Verified inventories, 7 states, all NPT chains, short pressure run, game tables and three echoes')
