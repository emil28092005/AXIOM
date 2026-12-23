"""Cross-check event times, energies, labels, frame distances and the AXM replay."""
import argparse
import csv
from io import StringIO
import math
import os
from pathlib import Path
import subprocess
import tempfile

from inspect96 import check, compare, records
from verify96 import ROOT

SAMPLE = ROOT/'free'
STUDY = ROOT/'study'


def inspect(folder, pairs, selected, call):
    compare(float(selected['md_fs']), float(call['md_fs']), 'cell time')
    events = records(folder/'capture.csv')
    check(len(events) == 8, 'missing captures')
    compare(sum(float(r['photon_eV']) for r in events), selected['emitted_eV'], 'sum of photons')
    links = {}
    for pair in pairs:
        for side in 'ab':
            p = int(pair['proton_'+side])
            links[p] = int(pair['electron_'+side]), int(pair['molecule'])
    for row in events:
        check(links[int(row['proton'])][0] == int(row['electron']), 'event label')
        compare(float(row['nm'])*float(row['photon_eV']), 1239.8419843320026, 'photon wavelength')
    frames = records(folder/'motion.csv')
    check(len(frames) == int(selected['frames']), 'nuclear frame count')
    check(frames[0]['pairs'] == '0' and frames[-1]['pairs'] == '4', 'initial and final pairs')
    compare(frames[0]['temperature_K'], 410., 'injected atomic temperature')
    compare(frames[-1]['heat_eV'], selected['heat_eV'], 'total heat')
    compare(frames[-1]['time_fs'], selected['md_fs'], 'MD clock')
    for pair in pairs:
        index = 1+max(i for i, x in enumerate(frames) if x['bound'+pair['molecule']] == '0')
        compare(frames[index]['time_fs'], pair['observed_since_fs'], 'last continuous sequence')
    with (folder/'atoms.xyz').open() as f:
        last_time = -1.
        for r in frames:
            check(f.readline().strip() == '8', 'atom count')
            line = f.readline()
            t = float(line.split('time_fs=')[1])
            compare(t, r['time_fs'], 'frame clock')
            check(t>last_time, 'time order')
            last_time=t
            coords = {}
            kinetic = 0.
            for j in range(8):
                item = f.readline().split()
                check(len(item)==10 and item[0]=='H', 'atom data')
                p, e, m = map(int, item[-3:])
                check((e, m)==links[p] and p not in coords, 'XYZ particle labels')
                coords[p]=tuple(map(float,item[1:4]))
                kinetic += sum(float(v)**2 for v in item[4:7])
            compare(kinetic*.5*1.00782503223*103.64269652680505, r['kinetic_eV'], 'XYZ kinetic energy')
            for pair in pairs:
                p,q = (int(pair['proton_'+s]) for s in 'ab')
                n = pair['molecule']
                d = math.dist(coords[p], coords[q])
                compare(d,r['r'+n+'_A'],'pair separation')
                if r['bound'+n]=='1':
                    check(d<=1.12 and float(r['singlet'+n])>.75, 'singlet criterion')
                    check(all(d<=math.dist(coords[v],coords[j])+1e-12
                              for v in (p,q) for j in coords if j not in (p,q)), 'mutual neighbours')
        check(f.read()=='','extra frames')
    isolated = frames[-211:]
    energies = [float(r['kinetic_eV'])+float(r['potential_eV']) for r in isolated]
    check(all(r['bath']=='0' and r['pairs']=='4' for r in isolated[1:]), 'isolation window')
    compare(last_time-float(isolated[0]['time_fs']),210.,'isolation interval')
    check(max(abs(e-energies[0]) for e in energies) <= float(selected['isolated_error_eV'])+1e-10,
          'isolated energy drift')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--all',action='store_true',help='re-run all 24 chambers')
    a = p.parse_args()
    tool = os.environ.get('AXIOM_LAYERS', str(ROOT.parents[1]/'bin/axiom-layers'))
    table = records(STUDY/'ancestry.csv')
    check(len(table)==96, 'ancestry sample size')
    for i, (row, parent) in enumerate(zip(table, records(SAMPLE/'parents.csv'))):
        check(i+1==int(row['molecule'])==int(parent['id']), 'wrong molecule')
        for k in ('proton_a','proton_b','electron_a','electron_b','cell','seed'):
            check(row[k]==parent[k], 'wrong ancestry '+k)
        src = SAMPLE/'input'/str(1+i//32)/'origin/feed'
        gas = records(src/'cells.csv')[(i//4)%8]
        for x,y in [('MD_fs','md_fs'),('gas_s','gas_s'),('photons_eV','emitted_eV'),
                    ('heat_eV','heat_eV'),('max_isolated_drift_eV','isolated_error_eV')]:
            compare(gas[x],row[y],x)
        check(gas['gas_seed']==row['gas_seed'],'gas seed')
    longest=max(table,key=lambda t: float(t['observed_since_fs']))
    check(longest['molecule']=='75','late pair')
    if a.all:
        data = subprocess.check_output([tool,'--origin96',SAMPLE], text=True)
        check(list(csv.DictReader(StringIO(data)))==table, 'chamber replays differ')
    with tempfile.TemporaryDirectory() as work:
        for number in [1,75]:
            folder = Path(work)/('Камера '+str(number))
            output = subprocess.check_output([tool,'--origin96',SAMPLE,str(number),folder], text=True)
            selected, = csv.DictReader(StringIO(output))
            check(selected==table[number-1], 'molecule export')
            i=4*((number-1)//4)
            inspect(folder,table[i:i+4],selected,table[number-1])
            if number==1:
                for file in ('atoms.xyz','motion.csv','capture.csv'):
                    check((folder/file).read_bytes()==(STUDY/'cell-1'/file).read_bytes(), 'bundled '+file)
        for invalid in (['97'],['0'],['1',folder]):
            r=subprocess.run([tool,'--origin96',SAMPLE,*invalid],capture_output=True)
            check(r.returncode!=0,'invalid export accepted')
    print('96 H2 parent records, 192 photons, two complete XYZ trajectories and energy checks OK')


if __name__ == '__main__':
    main()
