"""Rerun the electrostatics at identical coordinates using a record of XYZ frames."""
from pathlib import Path
from sys import argv
import csv
import math
import struct
import subprocess

packet = struct.Struct('<1168d')
xyz=Path(argv[2]).read_text().splitlines()
frames=[]
i=0
while i < len(xyz):
    n=int(xyz[i])
    assert 0<n<=192 and n%3==0
    state=[0.]*1168
    state[0]=n//3
    state[3]=5.0 if n==6 else (7.2*state[0])**(1./3)+0.8
    for j in range(n):
        element,x,y,z=xyz[i+j+2].split()
        assert element==('O' if j%3==0 else 'H')
        state[16+6*j:19+6*j]=map(float,(x,y,z))
    frames.append(state)
    i+=n+2

with subprocess.Popen([argv[1]],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as p,open(argv[3],'w') as f:
    writer=csv.writer(f)
    writer.writerow(['radius_A_zero_all','frames','mean_sites','mean_blended','mean_dipoles',
                     'force_rms_kJ_mol_A','peak_frame_rms_kJ_mol_A','mean_abs_delta_U_kJ_mol_water'])
    for radius in [3.5,4.,4.5,5.,5.5,6.,6.5,7.,7.5,8.,0.]:
        counts=[0,0,0]
        mse=peak=du=0.
        for a in frames:
            a[2]=radius
            p.stdin.write(packet.pack(*a))
            p.stdin.flush()
            b=packet.unpack(p.stdout.read(packet.size))
            assert sum(b[8:11])==b[0]*(b[0]-1)/2
            for j in range(3):
                counts[j]+=b[8+j]
            mse+=b[12]**2
            peak=max(peak,b[12])
            du+=abs(b[7]-b[11])/b[0]
        n=len(frames)
        if radius==0:
            assert mse==0 and du==0 and sum(counts[1:])==0
        writer.writerow([radius,n,*[round(c/n,6) for c in counts],round(math.sqrt(mse/n),8),
                         round(peak,8),round(du/n,8)])
