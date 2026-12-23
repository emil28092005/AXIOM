"""Build the optional high-accuracy H2 collision data set, fully offline.
Usage: python quantum/precision.py quantum [workers] [cache_directory]

Run reference.py first. Requires PySCF and NumPy at build time only.
The optional cache is a directory of intermediate .npz arrays for resuming.
"""
import csv
from concurrent.futures import ProcessPoolExecutor
import os
from pathlib import Path
import struct
import sys

os.environ.update(OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1', MKL_NUM_THREADS='1')
import numpy as np
from pyscf import gto, scf, fci, lib
lib.num_threads(1)
EV = 27.211386245988
BASIS = 'cc-pvqz'
NP, NQ = 129, 97
ATOM = gto.M(atom='H 0 0 0', basis=BASIS, spin=1, verbose=0)
AHF = scf.ROHF(ATOM).run()
assert AHF.converged


def radial(r):
    xyz = np.zeros((len(r),3))
    xyz[:,0] = r
    return (ATOM.eval_gto("GTOval_sph",xyz) @ AHF.mo_coeff[:,0])**2


def grid(d):
    # Half the distance sum minus d, and absolute difference divided by 2d.
    # This makes the positions of nuclei independent of separation in the table.
    p, q = np.meshgrid(10*np.linspace(0,1,NP)**2, 1-(1-np.linspace(0,1,NQ))**2)
    p, q = p.ravel(), q.ravel()
    xyz = np.zeros((len(p),3))
    xyz[:,2] = (d+p)*q
    xyz[:,0] = np.sqrt(p*(2*d+p)*(1-q*q))
    iso = radial(p+d*(1-q))+radial(p+d*(1+q))
    return xyz, iso


def solve(r, other=None):
    mol = gto.M(atom=[('H',(0,0,-r/2)), ('H',(0,0,r/2))], basis=BASIS,
                unit='Angstrom', verbose=0, symmetry='D2h')
    hf = scf.RHF(mol).run()
    assert hf.converged
    xyz, isolated = grid(r / (2*lib.param.BOHR))
    if other is not None:
        xyz = np.vstack((xyz, other))
    phi = mol.eval_gto("GTOval_sph", xyz) @ hf.mo_coeff
    data = []
    for singlet, sym, ns in [(True,'Ag',(1,1)),(False,'B1u',(2,0))]:
        solver = fci.FCI(hf, singlet=singlet)
        solver.spin = ns[0]-ns[1]
        solver.conv_tol = 1.e-12
        solver.max_cycle = 90
        solver.pspace_size = 0
        solver.davidson_only = True
        solver.wfnsym = sym
        e, v = solver.kernel(nelec=ns)
        assert solver.converged, (r, sym)
        dm = solver.make_rdm1(v, phi.shape[1], ns)
        assert abs(np.trace(dm)-2) < 1.e-8
        rho = (phi @ dm * phi).sum(axis=1)
        assert np.all(rho > 0)
        data.append(((e-2*AHF.e_tot)*EV, np.log(rho[:len(isolated)]/isolated),
                     rho[0], rho[len(isolated):]))
    return data


def worker(job):
    i, cache = job
    file = cache / f'ccq-{i}.npz' if cache else None
    if file and file.exists():
        with np.load(file) as f:
            return f['e'], f['lr'], f['mid']
    rows = solve(i/100)
    e, lr, mid = (np.array([row[j] for row in rows]) for j in range(3))
    if file:
        np.savez(file, e=e, lr=lr, mid=mid)
    return e, lr, mid


def compress(x):
    # Low rank approximation in the internuclear coordinate. Set rank from
    # the measured error in log rho, including the single precision conversion.
    values, vectors = np.linalg.eigh(x @ x.T)
    u = vectors[:,::-1]
    coeff = u[:,:112].astype('<f4')
    basis = (u[:,:112].T @ x).astype('<f4')
    for rank in range(12,113,4):
        approx = coeff[:,:rank] @ basis[:rank]
        err = np.max(abs(x-approx))
        if err < 1.e-5:
            print('Rank',rank,'maximum log density error',err)
            return coeff[:,:rank],basis[:rank]
    raise ArithmeticError(f'Insufficient rank: {err}')


def run(folder, workers, cache):
    if cache:
        cache.mkdir(exist_ok=True, parents=True)
    with (folder/'curves.csv').open() as f:
        reader = csv.reader(f)
        next(reader)
        ref = list(reader)
    assert len(ref) == 501
    rows = []
    with ProcessPoolExecutor(workers) as pool:
        for i, row in enumerate(pool.map(worker, [(i,cache) for i in range(25,526)])):
            e, lr, mid = row
            assert abs(e[0]-float(ref[i][3])) < 1e-7 and e[1] > e[0], (i, e, ref[i][3])
            rows.append(row)
            print('R', (25+i)/100, 'U', *e, 'mid', *mid, flush=True)
    energies = np.stack([x[0] for x in rows])
    midpoint = np.stack([x[2] for x in rows])
    fields = np.stack([x[1] for x in rows]).reshape(-1, NP*NQ)
    coeff, basis = compress(fields)
    with (folder/'ccq.csv').open('w',newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['R_A','singlet_eV','triplet_eV','singlet_mid_e_bohr^-3','triplet_mid_e_bohr^-3'])
        for i,(e,m) in enumerate(zip(energies,midpoint)):
            writer.writerow([(25+i)/100,*e,*m])
    atom = np.log(radial(np.arange(4096)*.005))
    with (folder/'ccq.bin').open('wb') as f:
        f.write(struct.pack('<4I',501, NP, NQ, basis.shape[0]))
        f.write(atom.astype('<f4').tobytes())
        f.write(coeff.tobytes())
        f.write(basis.tobytes())


if __name__ == '__main__':
    run(Path(sys.argv[1]), int(sys.argv[2]) if len(sys.argv)>2 else 1,
        Path(sys.argv[3]) if len(sys.argv)>3 else None)
