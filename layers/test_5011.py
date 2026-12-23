"""End-to-end check of the recorded 5011 game and the two 4.2 K branches."""
from hashlib import sha256
import json
import math
from pathlib import Path
import statistics
import sys
import tempfile

import glb96
from inspect96 import check, compare, initial_files, intensity, load, centroids, records, verify
from verify96 import ROOT, frames

BASE = Path(__file__).resolve().parents[1]
sys.path.append(str(BASE/'python'))
from slip import Drive

DATA = ROOT/'5011'
SERIES = BASE/'ports/gallery/series'


def check_run(folder, record, expected):
    info = verify(folder)
    check(frames(folder)<.06, 'echo grid')
    state = info['states'][-1]
    result = state['sequence_y'],state['hcp'],state['fcc']
    check(result==expected,'unexpected packing')
    check((record['layers4'],record['hcp'],record['fcc'])==result, '3D label mismatch')
    compare(info['density_kg_m3'], record['density'], 'density')
    for key in ('hcp','fcc'):
        compare(state['slice_'+key], record[key+'_slice'], 'slice average')
    name = record['name']
    for kind in ('glb','cna','axp'):
        payload = (SERIES/(name+'.'+kind)).read_bytes()
        check(sha256(payload).hexdigest()==record[kind+'_sha256'], 'catalogue digest')
    path = folder/'4K.axp'
    check(path.read_bytes()==(SERIES/(name+'.axp')).read_bytes(), 'wrong quantum paths')
    glb = glb96.build(glb96.arguments([str(folder),'test.glb'])).encode()
    check(glb==(SERIES/(name+'.glb')).read_bytes(), 'wrong GLB coordinates')
    # Direct sums, including all 256 slices for every detector position.
    box, paths, *_ = load(path)
    c = centroids(paths)
    readings = records(folder/'spectrum.csv')
    check(len(readings)==78, 'detector lines')
    for row in readings:
        wave=tuple(int(row[k]) for k in ('h','k','l'))
        values=[intensity(box,plane,wave) for plane in paths]
        compare(row['centroid_intensity'], intensity(box,c,wave), 'centroid intensity')
        compare(row['mean_slice_intensity'], statistics.fmean(values), 'slice intensity')
        compare(row['slice_stddev'], statistics.pstdev(values), 'slice scatter')
    print(name, *result, 'density',info['density_kg_m3'],'kg/m^3')


def replay(start, after):
    table=records(after/'drive.csv')
    check(len(table)==481, 'drive trajectory')
    with Drive(start,seed=42) as run, Drive(after) as saved, tempfile.TemporaryDirectory() as tmp:
        check(len(saved)==481 and saved.origin.seed==42, 'saved branch')
        for layer,angle in [(1,90),(5,-90)]:
            run.push(layer,angle,strength=3)
            run.step(80)
            run.step(160)
        check((run[240].pattern,run[240].hcp,run[240].fcc)==('ACBABC',32,60), 'first shift')
        check((run[480].pattern,run[480].hcp,run[480].fcc)==('ACBACB',0,96), 'second shift')
        ref=run[0].kinetic_eV+run[0].potential_eV
        for i,row in enumerate(table):
            f=run[i]
            check(f.time_fs==i*10==int(row['time_fs']) and f.pattern==row['sequence'], 'clock or stacking')
            g=saved[i]
            check(f.time_fs==g.time_fs and f.pattern==g.pattern, 'saved state labels')
            for k in ('work_eV','heat_eV','drift_eV','temperature_K','hcp','fcc'):
                compare(getattr(f,k),row[k],k)
            residual=f.kinetic_eV+f.potential_eV+f.trap_eV-ref-f.heat_eV-f.work_eV
            check(abs(residual)<.0001, 'energy error')
            compare(residual,f.drift_eV,'energy budget')
            for key in ('position','velocity'):
                for p,q in zip(getattr(f,key),getattr(g,key)):
                    check(math.dist(tuple(p),tuple(q))<1e-10,'trajectory')
        dest=Path(tmp)/'replay'
        run.branch(dest)
        check(initial_files(dest)==initial_files(after), 'wrong replay input')
        check((after/'plan.txt').read_bytes()==(dest/'plan.txt').read_bytes(), 'wrong branch plan')
    print('481 frames, 96 positions and velocities per frame, both shifts reproduced')


def main():
    before, after = DATA/'control',DATA/'after'
    check(initial_files(before)==initial_files(after), 'different source')
    for name in ('parents.csv','quench.axp','search.axp','glides.csv'):
        check((before/name).read_bytes()==(after/name).read_bytes(), 'different 9 K state')
    source=next(t for t in json.loads((SERIES/'index.json').read_text())['states'] if t['name']=='5011-24')
    record=json.loads((SERIES/'5011-after.json').read_text())
    check_run(before,source,('ACACAC',96,0))
    check_run(after,record,('ACBACB',0,96))
    movie=(SERIES/'5011-drive.glb').read_bytes()
    check(movie==(after/'two.glb').read_bytes() and
          sha256(movie).hexdigest()==record['drive_sha256'], 'recording mismatch')
    check((after/'final.glb').read_bytes()==(SERIES/'5011-after.glb').read_bytes(), 'snapshot mismatch')
    replay(before, after)


if __name__=='__main__':
    main()
