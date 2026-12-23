"""Recompute independent off-grid FCI values for the cc-pVQZ interpolation test."""
from pathlib import Path
import os
import sys
sys.path.insert(0, str(Path(__file__).parents[1]/'quantum'))
from precision import solve, radial, lib, np
import csv

rng = np.random.default_rng(2163)
with open(sys.argv[1], 'w', newline='') as f:
    out = csv.writer(f)
    out.writerow(['R_A','x_bohr','s_bohr','rho_s','rho_t','rho_atoms','e_s','e_t'])
    for r in [.253, .367, .481, .654, .74186, .825, 1.004, 1.374, 1.86, 2.753, 3.211, 4.724, 5.187]:
        d = r/(2*lib.param.BOHR)
        # Stratified samples between and outside both nuclei, including nuclei.
        xs = np.r_[0., d, d+.05, rng.uniform(-d-2,d+2,24), d+rng.normal(0,.4,16)]
        ys = np.r_[0., 0., .05, rng.uniform(0,3,24), rng.uniform(0,.6,16)]
        coords = np.column_stack((ys,np.zeros_like(xs),xs))
        singlet, triplet = solve(r, coords)
        atoms = radial(np.hypot(xs-d,ys))+radial(np.hypot(xs+d,ys))
        for x,y,a,b,c in zip(xs,ys,singlet[3],triplet[3],atoms):
            out.writerow([r,x,y,a,b,c,singlet[0],triplet[0]])
        f.flush()
        print('Probe',r,flush=True)
