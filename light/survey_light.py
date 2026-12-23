"""One source per energy, 357 translations each. Replay both H3 surfaces.

Input to forward.propagate is always photons and conditioning variables.
Each family has identical incoming energies, directions and emission times.
The pre-existing atomic survey is read only after all optical calculations.
"""
from argparse import ArgumentParser
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache
from decimal import Decimal as D
import json
from pathlib import Path

import backend
from bridge import incoming,prepare_shot,normalize,BASE
from controls import move_entrance
from experiment import encoded
from kinematics import check
from survey import ENERGY,DELAYS,STEPS,HORIZON,EXTENDED,extract,counts,save
from triad import Shot,Surface,diagnose,BASES

surface=lru_cache(maxsize=2)(Surface)
ROOT=BASE.parent/'triad'/'results'


@lru_cache(maxsize=10)
def center(i):
    # The same angular seed at 1.8 eV as in the interactive application.
    return prepare_shot(Shot(ENERGY[i],0.),31)


def photon_data(spec):
    # Includes selected angles, location axes and z/t/y coordinates.
    data=normalize(spec)
    for cell in data['cells']:
        for item in ('proton','electron'):
            cell[item]['at'][1]='translated'
    return data


def run(task):
    i,t=task
    e=ENERGY[i]
    first=center(i)
    target=Shot(e,t)
    j=3 if t<0 else 5
    offset=D(str(target.initial()[j]))-D(str(Shot(e,0.).initial()[j]))
    spec=move_entrance(first,offset)
    check(photon_data(first)==photon_data(spec),'Photon inputs changed')
    result,label,state,events=incoming(spec)
    check(state==target.initial() and label==target,'Atomic entrance differs')
    native=backend.verify(result,'rust')
    fields=dict(energy_eV=e,delay_fs=t,offset_A=offset,source=i,
                entrance_binary64_exact=1,lab_eV=result.report['incoming'][0],
                max_imbalance_eV=result.report['peak'],max_native_eV=native['max_component_eV'],
                max_miss_A=result.report['max_miss_A'])
    dt=STEPS[-1]
    for basis in BASES:
        s=surface(basis)
        last=s.last(state,dt,round(HORIZON/dt))
        status=diagnose(last)
        if status['outcome']=='pending':
            last=s.last(last,dt,round((EXTENDED-HORIZON)/dt))
            status=diagnose(last)
        fields[basis]=status['outcome']
        fields[basis+'-eV']=status['internal_eV']
    return fields


def compare(rows,destination):
    control={}
    for basis in BASES:
        survey=extract(ROOT/(basis+'-sweep.csv'),basis)
        subset=[]
        for r in rows:
            reference=survey[basis,'HHH',r['energy_eV'],r['delay_fs'],STEPS[-1]]
            check(reference['outcome']==r[basis],'Channel discrepancy')
            check((reference['internal_eV'] or None)==
                  (str(r[basis+'-eV']) if r[basis+'-eV'] is not None else None),'Energy mismatch')
            subset.append(reference)
        control[basis]=counts(subset)
    for i,e in enumerate(ENERGY):
        energies={r['lab_eV'] for r in rows if r['source']==i}
        check(len(energies)==1,'Beam energy changed')
    result=dict(histories=len(rows),origins=len(ENERGY),shifts=len(DELAYS),surfaces=control,
                entrance_binary64_exact=sum(r['entrance_binary64_exact'] for r in rows),
                trajectory_matches=len(rows)*len(BASES),
                max_balance_eV=max(float(r['max_imbalance_eV']) for r in rows),
                max_miss_A=max(float(r['max_miss_A']) for r in rows),
                max_native_eV=max(r['max_native_eV'] for r in rows))
    out=json.dumps(result,indent=2,allow_nan=False)
    (destination/'survey.json').write_text(out+'\n')
    print(out)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('--jobs',type=int,choices=range(1,17),default=3)
    args=parser.parse_args()
    target=args.directory
    (target/'sources').mkdir(exist_ok=True,parents=True)
    for i in range(len(ENERGY)):
        (target/'sources'/f'{i}.axl').write_bytes(encoded(center(i)))
    records=[]
    tasks=[(i,t) for i in range(len(ENERGY)) for t in DELAYS]
    with ProcessPoolExecutor(args.jobs) as pool:
        for j,record in enumerate(pool.map(run,tasks,chunksize=3),1):
            records.append(record)
            if j%100==0 or j==len(tasks):print(j,len(tasks),flush=True)
    save(target/'translations.csv',records)
    compare(records,target)
