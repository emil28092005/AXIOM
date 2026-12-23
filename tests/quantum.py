"""Test either Rattle or Rust hydrogen solver against independent PySCF values."""
from pathlib import Path
from math import exp, isfinite
import csv,struct,subprocess,sys

binary = subprocess.check_output([sys.argv[1]],timeout=120)
assert len(binary)==(501*16+801*4)*8
points=list(struct.iter_unpack('<16d',binary[:501*128]))
radial=list(struct.iter_unpack('<4d',binary[501*128:]))
error=[0.]*4
with open(Path(__file__).with_name("pyscf.csv")) as f:
    reader=csv.reader(f)
    next(reader)
    reference=[list(map(float,x)) for x in reader]
assert len(reference)==501
for p,q in zip(points,reference):
    assert all(map(isfinite,p)) and abs(p[0]-q[0])<1e-12
    assert p[2]>p[1] and 0<p[7]<0.50000001
    r=p[0]/(2*p[15])
    psi=sum(c*exp(-a*r*r) for c,a in zip(p[8:11],[3.42525091,.62391373,.16885540]))
    mid=4*psi*psi*(1-p[7])/(1+p[6])
    for k,x in enumerate([p[1],p[2],p[7],mid]):
        error[k]=max(error[k],abs(x-q[k+1]))
    assert abs((p[11]-p[1])*(p[12]-p[1])-p[13]**2)<1e-12
    assert abs(p[14]+13.605693122994)<1e-12
assert max(error)<2e-9,error
print('501 points, worst absolute errors vs PySCF [singlet,triplet,u²,density]:',error)
assert abs(points[-1][4])<1e-6 and abs(points[-1][5])<1e-6
assert abs(min(points,key=lambda p:p[1])[0]-.73)<1e-8
assert points[0][4]>0 and points[49][4]<-5.5 and points[49][5]>0
assert radial[40][1]<1e-20
for k in range(4):
    assert all(isfinite(p[k]) and p[k]>=0 for p in radial)
    integ=(radial[0][k]+radial[-1][k]+sum((4 if i%2 else 2)*radial[i][k] for i in range(1,800)))*.05/3
    assert abs(integ-1)<5e-6,integ
    print('Integrated radial probability',k+1,integ)
