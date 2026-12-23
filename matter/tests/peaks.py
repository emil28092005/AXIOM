"""Pipe test with an ideal 2x2x2 FCC reference and random off-lattice sites."""
import cmath
import math
import random
import struct
import subprocess
import sys

binary=sys.argv[1]
rng=random.Random(741)
pack=struct.Struct('<100d')
data=bytearray()
exact=[]
L=10.4

def add(momentum,sites):
    data.extend(pack.pack(L,*momentum,*(v for point in sites for v in point)))
    amp=sum(cmath.exp(2j*math.pi*sum(a*b for a,b in zip(momentum,p))/L) for p in sites)
    expected=abs(amp/32)**2
    exact.append(expected)
    return expected

fcc=[((i-1.5)*L/4,(j-1.5)*L/4,(k-1.5)*L/4)
     for i in range(4) for j in range(4) for k in range(4) if (i+j+k)%2==0]
for h in range(4):
    for k in range(4):
        for l in range(4):
            value=add((2*h,2*k,2*l),fcc)
            if abs(value-int(h%2==k%2==l%2))>1.e-12:
                raise ValueError('Reference lattice')
for _ in range(159):
    add([rng.uniform(-13,13) for _ in range(3)],
        [[rng.uniform(-7,7) for _ in range(3)] for i in range(32)])
payload=subprocess.run([binary],input=data,stdout=subprocess.PIPE,check=True,timeout=60).stdout
values=struct.unpack(f'<{len(exact)}d',payload)
err=max(abs(a-b) for a,b in zip(values,exact))
if not all(math.isfinite(x) and 0<=x<=1.+1.e-11 for x in values) or err>1.e-11:
    raise ValueError(f'Intensity error {err}')
for invalid in [data[:799],pack.pack(L,0,1,1,math.inf,*[0]*95),bytes(800)]:
    result=subprocess.run([binary],input=invalid,stdout=subprocess.PIPE,timeout=10)
    if result.returncode not in (1,2) or result.stdout:
        raise ValueError('Invalid input accepted')
print(f'Rattle diffraction: {len(values)} reciprocal points, max absolute error {err:.3g}')
