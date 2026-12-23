"""Build the 3D catalogue from the 12 matched pairs and the separate example.

python3 -B layers/series96.py path/to/trials new-folder --jobs 4
Copy "series" and "native/starts" next to project.godot in ports/gallery.
No rendering software is needed. Native inputs are required only to replay
the classical 9 K experiment. AXP, GLB and CNA suffice for 4.2 K visualisation.
Use --record-only when only rebuilding the separate two-move recording.
"""
from argparse import ArgumentParser
from concurrent.futures import ProcessPoolExecutor
from hashlib import sha256
import json
from pathlib import Path

from glb96 import build, arguments
from inspect96 import check, centroids, classifications, labels, load, same_start, pressure
from verify96 import ROOT

PALETTE = {'other':0, 'hcp':1, 'fcc':2}


def save(path, data):
    if path.exists():
        check(path.read_bytes()==data, f'Conflicting file {path}')
        return
    path.parent.mkdir(parents=True,exist_ok=True)
    tmp=path.with_suffix(path.suffix+'.tmp')
    tmp.write_bytes(data)
    tmp.replace(path)


def prepare(task):
    seed, field, root, target = task
    reference=seed==5011 and field==24 and (root/'drive.axd').is_file()
    name = '5011-after' if reference else f'{seed}-{field}'
    files = target/'series'
    fmt = files/(name+'.glb')
    info = json.loads((root/'summary.json').read_text())
    cold = info['states'][-1]
    src = root/'4K.axp'
    length, paths, stage, temp, steps = load(src)
    check((stage, temp, steps, len(paths))==('4K', 4.2, 1400, 256), 'incomplete sample')
    summary = pressure(root)
    check(abs(info['density_kg_m3']-summary['density_kg_m3'])<1e-8, 'density')
    check(labels(root)>0, 'missing records')
    centre = classifications(length,centroids(paths))
    check((centre.count('hcp'),centre.count('fcc'))==(cold['hcp'],cold['fcc']), 'CNA')
    raw = src.read_bytes()
    tags = bytes(PALETTE[c] for plane in paths for c in classifications(length,plane))
    for label in ('hcp','fcc'):
        check(tags.count(PALETTE[label])==256*cold['slice_'+label], 'slice count')
    save(files/(name+'.axp'), raw)
    save(files/(name+'.cna'), tags)
    glb = build(arguments([str(root), str(fmt)])).encode()
    save(fmt, glb)
    blank = info['states'][0]
    if not reference and blank['sequence']!='------':
        folder=target/'native/starts'/name
        for path in (root/'input').rglob('*'):
            if path.is_file():
                save(folder/path.relative_to(root),path.read_bytes())
        for file in ('parents.csv','plan.txt','quench.axp','search.axp','glides.csv'):
            save(folder/file, (root/file).read_bytes())
        for file in (root/'frames').glob('0[012]-*'):
            save(folder/'frames'/file.name, file.read_bytes())
    print(name,blank['sequence'],cold['sequence'],cold['hcp'],cold['fcc'],flush=True)
    return dict(name=name, seed=seed, field=field, layers9=blank['sequence'],
                layers4=cold['sequence'], hcp=cold['hcp'], fcc=cold['fcc'],
                hcp_slice=cold['slice_hcp'], fcc_slice=cold['slice_fcc'],
                density=info['density_kg_m3'], wave=cold['max_wave'], peak=cold['peak_centroids'],
                glb_sha256=sha256(glb).hexdigest(), axp_sha256=sha256(raw).hexdigest(),
                cna_sha256=sha256(tags).hexdigest())


def add_record(folder, target, original):
    check(not (original/'drive.axd').exists(), 'initial world expected')
    for name in ('parents.csv', 'quench.axp','search.axp','glides.csv'):
        check((original/name).read_bytes()==(folder/name).read_bytes(), 'wrong start for recording')
    item=prepare((5011,24,folder,target))
    check(item['name']=='5011-after' and item['layers4']=='ACBACB', 'wrong recorded branch')
    path=target/'series/5011-drive.glb'
    clip=build(arguments([str(folder),str(path),'--mode','pulse'])).encode()
    save(path,clip)
    item['drive_sha256']=sha256(clip).hexdigest()
    save(target/'series/5011-after.json',(json.dumps(item,indent=2,allow_nan=False)+'\n').encode())


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('trials',type=Path, help='12 pairs, or the original 5011/24 folder with --record-only')
    parser.add_argument('--record-only',type=Path,help='Build only the separate recording from the two-pulse folder')
    parser.add_argument('--record',type=Path,help='Also build the separate two-pulse recording')
    parser.add_argument('output',type=Path)
    parser.add_argument('--jobs',type=int,choices=range(1,17),default=2)
    a=parser.parse_args()
    if a.record_only:
        add_record(a.record_only,a.output,a.trials)
        return
    cases=[]
    for seed in [20261223,*range(5001,5013)]:
        if seed==20261223:
            x,y=ROOT/'pair/Hydrogen96',ROOT/'pair/Field24'
            same_start(x,y,seed,31,1024182)
        else:
            x,y=[a.trials/str(seed)/str(k) for k in (0,24)]
            same_start(x,y,seed,seed+20000,seed+30000)
        cases.extend([(seed,0,x,a.output),(seed,24,y,a.output)])
    with ProcessPoolExecutor(max_workers=a.jobs) as pool:
        items=list(pool.map(prepare,cases))
    check(sum(v['layers9']!='------' for v in items)==14, '9 K starts')
    text = json.dumps(dict(version=1,states=items),indent=2,allow_nan=False)
    save(a.output/'series/index.json', (text+'\n').encode())
    if a.record:
        add_record(a.record,a.output,a.trials/'5011/24')
    print('26 cold states, 6656 slices, 14 layered 9 K samples (13 + demonstration)')


if __name__=='__main__':
    main()
