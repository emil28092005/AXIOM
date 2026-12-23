"""Optional check of the nuclear solver, using an independent finer grid.

Uses a cubic spline, second order central differences and Richardson
extrapolation in scipy. Expects hydrogen and vibration executable paths.
"""
import os
os.environ.update(OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')
from pathlib import Path
import subprocess
import sys
import numpy as np
from scipy.interpolate import CubicSpline
from scipy.linalg import eigh_tridiagonal

root=Path(__file__).parents[1]
ref=np.loadtxt(root/'quantum/curves.csv',skiprows=1,delimiter=',')
masses=[52.19842464489176,69.58638307865205,104.34504241945712]
data=subprocess.check_output([sys.argv[1]])
sto=np.frombuffer(data,dtype='<f8',count=501*16).reshape(501,16)[:,4]


def solve(potential, mu, intervals):
    grid=np.linspace(.25,5.25,intervals+1)
    dx=5./intervals
    c=.6582119569509067**2/(2*mu*dx**2)
    diag=2*c+potential(grid[1:-1])
    return eigh_tridiagonal(diag,np.full(len(diag)-1,-c),eigvals_only=True,
                            select='i',select_range=(0,5))


for name,u in zip(['STO-3G','cc-pVDZ','cc-pVTZ','cc-pVQZ'],[sto,*ref[:,1:].T]):
    packet=subprocess.check_output([sys.argv[2]],input=u.tobytes())
    values=np.frombuffer(packet,dtype='<f8').reshape(3,6,502)[:,:,0]
    spline=CubicSpline(ref[:,0],u)
    for j,mu in enumerate(masses):
        extrap=(4*solve(spline,mu,10000)-solve(spline,mu,5000))/3
        errors=(values[j]-extrap)*8065.54393734921
        deviation=abs(errors[1]-errors[0])
        print(name,['H2','HD','D2'][j], 'max level error',abs(errors).max(),
              'band deviation / cm^-1',deviation)
        assert deviation < .03
