"""Independent reference from PySCF. Needed only to regenerate the frozen test data."""
import os,sys,csv
os.environ['OMP_NUM_THREADS']='1'
os.environ['OPENBLAS_NUM_THREADS']='1'
from pyscf import gto, scf, fci, lib
import numpy as np
lib.num_threads(1)

def solve(distance):
    mol = gto.M(atom=f'H 0 0 0; H {distance} 0 0', unit='Angstrom',basis='sto-3g',verbose=0)
    hf=scf.RHF(mol).run()
    assert hf.converged
    singlet=fci.FCI(hf,singlet=True)
    energy,vector=singlet.kernel()
    trip=fci.FCI(hf,singlet=False)
    trip.spin=2
    high=trip.kernel(nelec=(2,0))[0]
    dm=singlet.make_rdm1(vector,2,(1,1))
    mid=np.array([[distance/2/lib.param.BOHR,0.,0.]])
    value=mol.eval_gto('GTOval_sph',mid)@hf.mo_coeff
    return energy,high,dm[1,1]/2,(value@dm@value.T)[0,0]

with open(sys.argv[1],"w") as out:
    writer=csv.writer(out)
    writer.writerow(['R_A','singlet_Eh','triplet_Eh','u2_weight','midpoint_e_a0^-3'])
    for i in range(501):
        r=(25+i)/100
        writer.writerow([r,*solve(r)])
