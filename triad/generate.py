"""Generate ab initio collinear H, H2 and H3 energies with PySCF.

Only for reproducing the electronic tables. The viewer, molecular dynamics
and audit of the stored data never need a quantum chemistry installation.
"""
from argparse import ArgumentParser
from concurrent.futures import ProcessPoolExecutor, as_completed
from functools import lru_cache
import csv
import json
import math
import os
from pathlib import Path
import sys
import time

for name in ('OMP_NUM_THREADS','OPENBLAS_NUM_THREADS','MKL_NUM_THREADS','BLIS_NUM_THREADS'):
    os.environ[name]='1'
import numpy as np
from pyscf import gto, scf, fci, lib, ao2mo
import pyscf
lib.num_threads(1)

EV=27.211386245988
N=97
R0=0.25
STEP=0.035
GRID=tuple(R0*math.exp(j*STEP) for j in range(N))
BASES=('cc-pvdz','cc-pvtz')


def need(ok,detail):
    if not ok:
        raise ValueError(detail)


@lru_cache(maxsize=3)
def atom(basis):
    # For one electron the lowest generalized eigenvalue is exact in this basis.
    mol=gto.M(atom='H 0 0 0', basis=basis, unit='Angstrom', spin=1, verbose=0)
    solver=scf.ROHF(mol)
    e,c=solver.eig(solver.get_hcore(),solver.get_ovlp())
    return float(e[0])


@lru_cache(maxsize=3)
def one_s(basis):
    mol=gto.M(atom='H 0 0 0', basis=basis, unit='Angstrom', spin=1, verbose=0)
    solver=scf.ROHF(mol)
    return solver.eig(solver.get_hcore(),solver.get_ovlp())[1][:,0]


def guess(orbitals):
    # Project localized neutral valence bonds into the determinant basis.
    # A default one-determinant guess can converge in the wrong inversion
    # sector on the diagonal, or to triplet H2 + H at large separations.
    a,b=orbitals[:2]
    if len(orbitals)==2:
        ci=np.outer(a,b)+np.outer(b,a)
    else:
        d=orbitals[2]
        js,ks=np.tril_indices(len(a),-1)
        def pair(x,y):
            return x[ks]*y[js]-x[js]*y[ks]
        ci=np.outer(pair(a,b),d)+np.outer(pair(b,d),a)+2.*np.outer(pair(a,d),b)
    return ci/np.linalg.norm(ci)


def spin_doublet(ci, n):
    # For 2 up / 1 down, S^2 = 3/4 + ||S+ psi||^2. The amplitude of
    # i < j < k is psi[ij,k] - psi[ik,j] + psi[jk,i].
    from itertools import combinations
    i,j,k=np.array(list(combinations(range(n),3))).T
    p=j*(j-1)//2+i
    q=k*(k-1)//2
    z=ci[p,k]-ci[q+i,j]+ci[q+j,i]
    return float(.75+np.dot(z,z))


def solve(x,y,basis,guard=0,density=False):
    geom=[('H',(0.,0.,-x)),('H',(0.,0.,0.))]
    if y is not None:
        geom.append(('H',(0.,0.,y)))
    spin=int(y is not None)
    mol=gto.M(atom=geom,basis=basis,spin=spin,verbose=0,symmetry='C2v',unit='Angstrom')
    hf=scf.ROHF(mol)
    h=hf.get_hcore()
    s=hf.get_ovlp()
    occupied=np.kron(np.eye(mol.natm),one_s(basis))
    if guard==2:
        hf.kernel()
        c=hf.mo_coeff
    else:
        # A spherical neutral-atom Fock guess improves Davidson conditioning.
        j,k=hf.get_jk(mol,occupied.T@occupied)
        _,c=hf.eig(h+j-.5*k,s)
    # Full CI is invariant to the choice of orthonormal molecular orbitals.
    # C2v simply blocks determinants. The collinear ground state is in A1.
    err=np.max(abs(c.T@s@c-np.eye(c.shape[1])))
    need(err<1.e-6, ('ill-conditioned basis',x,y,err))
    n=c.shape[1]
    h1=c.T@h@c
    eri=ao2mo.kernel(mol,c)
    nt=mol.nelec
    if n>=64:
        # The large augmented reference has 75 orbitals. Use explicit
        # occupation lists rather than a 64-bit determinant symmetry mask.
        fw=fci.direct_spin1.FCISolver(mol)
    else:
        fw=fci.direct_spin1_symm.FCISolver(mol)
        fw.orbsym=hf.get_orbsym(c)
        fw.wfnsym='A1'
    fw.spin=spin
    fw.conv_tol=1.e-11
    fw.max_cycle=160
    fw.max_space=32 if guard else 24
    fw.pspace_size=0
    fw.davidson_only=True
    if guard:
        fci.addons.fix_spin_(fw,shift=.4,ss=.75*spin)
    ci0=guess(occupied@s@c)
    e,v=fw.kernel(h1,eri,n,nt,ecore=mol.energy_nuc(),ci0=ci0)
    s2=spin_doublet(v,n) if n>=64 else float(fw.spin_square(v,n,nt)[0])
    if not (fw.converged and math.isfinite(e) and abs(s2-.75*spin)<1.e-6):
        if guard<2:
            return solve(x,y,basis,guard+1,density)
        raise ValueError(('FCI did not converge to the chosen spin',x,y,fw.converged,e,s2))
    out=[float(e),s2,guard,float(err)]
    if not density:
        return out
    d=fw.make_rdm1(v,n,nt)
    return out,mol,c@d@c.T


def filename(folder,i,j):
    return folder/('pair-%03d.json'%i if j<0 else '%03d-%03d.json'%(i,j))


def point(job):
    base,basis,i,j=job
    path=filename(base,i,j)
    x,y=GRID[i],GRID[j] if j>=0 else None
    if path.is_file():
        a=json.loads(path.read_text())
        need(a[:3]==[basis,x,y] and len(a)==7,'Incompatible cache')
        return a
    record=[basis,x,y,*solve(x,y,basis)]
    temp=path.with_suffix('.tmp')
    temp.write_text(json.dumps(record,allow_nan=False))
    temp.replace(path)
    return record


def tasks(base,basis):
    for i in range(N):
        yield base,basis,i,-1
    # The first subset allows an independent, coarser-grid check.
    for spacing in (4,2,1):
        for i in range(0,N,spacing):
            for j in range(i,N,spacing):
                if spacing<4 and i%(spacing*2)==j%(spacing*2)==0:
                    continue
                yield base,basis,i,j


def write(folder,basis,items):
    e=atom(basis)
    with (folder/(basis+'.csv')).open('w',newline='') as stream:
        writer=csv.writer(stream,lineterminator='\n')
        writer.writerow(['i','j','left_A','right_A','total_Ha','S2','spin_check','max_overlap_error','V_eV'])
        writer.writerow([-1,-1,'','',e,.75,0,0.,0.])
        for (i,j),r in sorted(items.items()):
            _,x,y,total,s2,guard,err=r
            writer.writerow([i,j,x,y,total,s2,guard,err,(total-e*(2+int(j>=0)))*EV])


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('destination',type=Path)
    parser.add_argument('--basis',choices=BASES,required=True)
    parser.add_argument('--jobs',type=int,default=3,choices=range(1,17))
    parser.add_argument('--refine',type=int,choices=(1,2,4),default=1)
    args=parser.parse_args()
    base=args.destination/('vb-'+args.basis)
    base.mkdir(exist_ok=True,parents=True)
    work=[job for job in tasks(base,args.basis) if job[3]<0 or
          job[2]%args.refine==job[3]%args.refine==0]
    print('PySCF',pyscf.__version__,'basis',args.basis,'jobs',args.jobs,
          'atom',atom(args.basis),'grid',N,'tasks',len(work),flush=True)
    todo=[]
    items={}
    for job in work:
        if filename(base,*job[2:]).is_file():
            items[job[2:]]=point(job)
        else:
            todo.append(job)
    print('Remaining',len(todo),flush=True)
    start=time.monotonic()
    errors=[]
    with ProcessPoolExecutor(args.jobs) as pool:
        futures={pool.submit(point,j):j for j in todo}
        for k,fut in enumerate(as_completed(futures),1):
            ident=futures[fut][2:]
            try:
                items[ident]=fut.result()
            except Exception as exc:
                errors.append(ident)
                print('Failed',ident,exc,flush=True)
            if k%50==0 or k==len(todo):
                print(k,len(items),round(time.monotonic()-start,1),'s',flush=True)
    need(not errors,errors)
    need(len(items)==N+(1+(N-1)//args.refine)*(2+(N-1)//args.refine)//2,'Wrong grid size')
    write(args.destination,args.basis,items)


if __name__=='__main__':
    main()
