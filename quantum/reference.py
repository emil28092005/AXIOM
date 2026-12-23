"""Rebuild the optional Born-Oppenheimer curves used for the spectroscopy lab.

Usage: python quantum/reference.py quantum/curves.csv [workers]
Dependencies (generation only): PySCF, numpy. A single process is enough.
"""
import csv
import os
from pathlib import Path
import sys
from concurrent.futures import ProcessPoolExecutor

os.environ.update(OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1', MKL_NUM_THREADS='1')
from pyscf import fci, gto, lib, scf
lib.num_threads(1)
BASES = ('cc-pvdz', 'cc-pvtz', 'cc-pvqz')
EV = 27.211386245988

def single(basis):
    atom = gto.M(atom='H 0 0 0', basis=basis, spin=1, verbose=0)
    hf = scf.ROHF(atom).run()
    assert hf.converged
    return hf.e_tot

def ground(basis, r):
    mol = gto.M(atom=f'H 0 0 0; H {r} 0 0', unit='Angstrom', basis=basis,
                symmetry='D2h', verbose=0)
    hf = scf.RHF(mol).run()
    assert hf.converged
    solver = fci.FCI(hf, singlet=True)
    solver.wfnsym = 'Ag'
    solver.davidson_only = True
    solver.pspace_size = 0
    solver.conv_tol = 1e-12
    solver.max_cycle = 90
    energy, _ = solver.kernel()
    assert solver.converged, (basis, r)
    return energy

def row(i):
    r = i / 100
    return [r, *[ground(basis, r) for basis in BASES]]

if __name__ == '__main__':
    dest = Path(sys.argv[1])
    assert not dest.is_dir()
    workers = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    asymptotes = [2 * single(basis) for basis in BASES]
    temp = dest.with_suffix('.tmp')
    with temp.open('w', newline='') as f, ProcessPoolExecutor(workers) as pool:
        out = csv.writer(f)
        out.writerow(['R_A', *[basis+'_eV' for basis in BASES]])
        for r, *val in pool.map(row, range(25, 526)):
            u = [(x - y) * EV for x, y in zip(val, asymptotes)]
            out.writerow([r, *u])
            f.flush()
            print(f'{r:.2f} Å', *u, flush=True)
    temp.replace(dest)
