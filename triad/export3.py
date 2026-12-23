"""Create a glTF 2.0 animation of H nuclei, without adding geometric bonds."""
from argparse import ArgumentParser
from pathlib import Path
import json
import sys
from motion import Motion
from triad import PROJECT,check

sys.path.insert(0,str(PROJECT/'layers'))
from geometry96 import BinaryScene

COLORS=[('Left',(.14,.43,1.)),('Center',(.036,.83,.66)),('Right',(1.,.39,.075))]


def build(record,rate=8.,scale=.1):
    check(.1<=rate<=5000 and .001<=scale<=10.,'Invalid export rate or scale')
    m=json.loads(json.dumps(record.meta,sort_keys=True,allow_nan=False))
    radius=.173
    info=dict(mode='triad',model='collinear',periodic=False,particles=len(m['atoms']),
              frames=len(record.rows),metres_per_angstrom=scale,markers_radius_A=radius,
              fs_per_second=rate,duration_fs=m['fs'],experiment=m)
    name='Recombination' if m['direction']==1 else 'Reverse'
    scene=BinaryScene(name,info,radius*scale)
    scene.doc['asset']['generator']='AXIOM / triad'
    scene.animation(name,[i/(10*rate) for i in range(len(record.rows))])
    for j,c in enumerate(m['atoms']):
        tags=dict(nucleus=j+1,isotope=c,mass_u=record.rows[0][j])
        if m['captures']:
            tags['capture']=m['captures'][j]
        coords=[(s[3+j]*scale,0.,0.) for s in record.rows]
        scene.add(f'{c}_{j+1:03}',scene.mesh(*COLORS[j]),coords,tags)
    return scene


def save(record,path,rate=8.,scale=.1):
    data=build(record,rate,scale).encode()
    path.parent.mkdir(parents=True,exist_ok=True)
    with path.open('xb') as f:
        f.write(data)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('out',type=Path)
    parser.add_argument('--rate',type=float,default=8.)
    parser.add_argument('--scale',type=float,default=.1)
    args=parser.parse_args()
    save(Motion.open(args.source),args.out,args.rate,args.scale)
