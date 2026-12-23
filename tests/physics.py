"""Black-box tests for either compiler backend. No third-party modules needed."""
import math
import struct
import subprocess
import sys

packet = struct.Struct('<1168d')
proc = subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE)

def run(s, steps=0, force=False):
    s = list(s)
    s[1] = steps
    s[13] = float(force)
    proc.stdin.write(packet.pack(*s))
    proc.stdin.flush()
    out = list(packet.unpack(proc.stdout.read(packet.size)))
    assert all(math.isfinite(x) for x in out)
    assert sum(out[8:11]) == out[0]*(out[0]-1)/2
    return out

def dimer(r, radius):
    s = [0.0]*1168
    s[:5] = [2, 0, radius, 50, 0]
    # Break symmetry so torque, dipole and switch errors cannot cancel.
    for i, point in enumerate([(0,0,0),(.84,.55,.03),(-.83,.52,.08),
                               (r,0,0),(r+.3,.72,.64),(r-.94,-.3,.2)]):
        s[16+6*i:19+6*i] = point
    return s

def check():
    max_error = 0
    for r in [3.1,4.5,4.501,5.17,5.99,6.,7.3]:
        s = dimer(r,4.5)
        field = run(s,force=True)
        assert field[8 if r<=4.5 else 10 if r>=6 else 9] == 1
        force = [0.0]*3
        torque = [0.0]*3
        for i in range(6):
            for d in range(3):
                pos = 16+i*6+d
                h = 1e-5
                plus,minus = s.copy(),s.copy()
                plus[pos] += h
                minus[pos] -= h
                fd = (run(minus)[7]-run(plus)[7])/(2*h)
                max_error = max(max_error,abs(field[pos+3]-fd))
                force[d] += field[pos+3]
                j,k=16+i*6+(d+1)%3,16+i*6+(d+2)%3
                torque[d] += s[j]*field[k+3]-s[k]*field[j+3]
        assert max(map(abs,force))<1e-9 and max(map(abs,torque))<1e-9
        assert run(dimer(r,0))[12]==0
    print('Max gradient error (126 coordinates):',max_error)
    assert max_error < 2e-6
    for r in [4.500000001,5.999999999]:
        assert run(dimer(r,4.5))[9]==1
    for radius in [0,3.5,4.5,8.]:
        s=run(dimer(3.8,radius))
        initial=s[6]+s[7]
        drift=0.
        for i in range(100):
            s=run(s,40)
            drift=max(drift,abs(s[6]+s[7]-initial))
        print('NVE, radius',radius,'max |dE|, 1 ps sampled every 10 fs:',drift)
        assert drift<0.15
    s=run(dimer(3.8,4.5))
    t=run(s,120)
    for i in range(6):
        for a in range(3):
            t[19+i*6+a]*=-1
    back=run(t,120)
    err=max(abs(s[16+6*i+d]-back[16+6*i+d]) for i in range(6) for d in range(3))
    print('Time reversal error, Å:',err)
    assert err < 1e-9
    s=dimer(3.8,4.5)
    s[4]=300
    a=run(s,500)
    assert a[5]>0 and a==run(s,500)
    print('Deterministic thermostat and reference mode OK')

try:
    check()
finally:
    proc.stdin.close()
    assert proc.wait(timeout=10)==0
