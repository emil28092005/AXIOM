"""Check both outcomes of one experiment from the same 192 captures."""
from pathlib import Path
import json
import tempfile

import glb96
from inspect96 import check, compare, records, same_start, verify, xyz
from scan96 import LINES, HEADER, adaptive_line, scan
from verify96 import ROOT, frames


def main():
    demo = ROOT/'pair'
    left, right = demo/'Hydrogen96', demo/'Field24'
    same_start(left, right, 20261223, 31, 1024182)
    check((left/'compression.glb').read_bytes() == (right/'compression.glb').read_bytes(), 'GLB')
    ancestry = records(demo/'ancestry.csv')
    check(len(ancestry)==96, 'missing molecule')
    for desc, link in zip(ancestry, records(left/'parents.csv')):
        for key in ('cell', 'seed', 'proton_a', 'proton_b', 'electron_a', 'electron_b'):
            check(desc[key]==link[key], 'parent particle')
        check(desc['molecule']==link['id'] and 0<=float(desc['observed_since_fs'])<=float(desc['md_fs']),
              'time of bonding')
    for root, counts, wave in [(left,(7,16),[5,0,1]),(right,(64,32),[0,0,6])]:
        result = verify(root)
        check(json.loads(json.dumps(result))==json.loads((root/'audit.json').read_text()), 'audit')
        compare(result['radiation_eV'], 2751.08726556375, 'photons')
        error = frames(root)
        cold = json.loads((root/'summary.json').read_text())['states'][-1]
        check((cold['hcp'], cold['fcc'])==counts and cold['max_wave']==wave, 'structure')
        axp = root/'4K.axp'
        table = records(root/'detector.csv')
        lines = [*LINES, adaptive_line(axp)]
        measured = list(scan(axp, lines, verify=True))
        check(len(table)==len(measured)==78, 'detector row count')
        for actual, ref in zip(measured, table):
            for name, value in zip(HEADER, actual):
                compare(value, ref[name], 'Rattle '+name)
        line, = [r for r in measured if r[:3]==wave]
        compare(line[3], cold['peak_centroids'], 'main peak')
        compare(line[4], cold['peak_slices'], 'main peak on slices')
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            xyz(axp, folder/'4K.xyz')
            for name, mode in [('4K.glb','state'),('compression.glb','compression')]:
                glb96.export(glb96.arguments([str(root), str(folder/name), '--mode', mode]))
            for name in ('4K.xyz', '4K.glb', 'compression.glb'):
                check((root/name).read_bytes()==(folder/name).read_bytes(), name)
        print(f"{root.name}  674 frames, 78 points, HCP/FCC {counts}, maximum echo error {error:.6f} mm")


if __name__ == '__main__':
    main()
