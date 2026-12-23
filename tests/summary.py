"""Write a comparison of the 12 nuclear spectra as a portable CSV."""
import csv
from pathlib import Path
import struct
import subprocess
import sys

data = subprocess.check_output([sys.argv[1]], timeout=120)
sto = [point[4] for point in struct.iter_unpack('<16d', data[:501*128])]
with (Path(__file__).parents[1] / 'quantum/curves.csv').open() as f:
    reader = csv.reader(f)
    next(reader)
    potentials = list(zip(*[list(map(float, row)) for row in reader]))[1:]
experiment = [4161.16636, 3632.16052, 2993.61706]  # Niu et al., 2014, Table 4
with open(sys.argv[3], 'w', newline='') as f:
    writer = csv.writer(f)
    writer.writerow(['basis', 'species', 'J', 'E0_eV', 'E1_eV', 'transition_cm^-1',
                     'experiment_cm^-1', 'error_percent', 'period_fs'])
    for name, u in zip(['STO-3G', 'cc-pVDZ', 'cc-pVTZ', 'cc-pVQZ'], [sto, *potentials]):
        raw = subprocess.check_output([sys.argv[2]], input=struct.pack('<501d', *u), timeout=60)
        block = list(struct.iter_unpack('<502d', raw))
        for j, isotope in enumerate(['H2', 'HD', 'D2']):
            e0, e1 = block[6*j][0], block[6*j+1][0]
            w = (e1-e0) * 8065.54393734921
            error = (w/experiment[j]-1)*100
            writer.writerow([name, isotope, 0, e0, e1, w, experiment[j], error,
                             4.135667696923859/(e1-e0)])
