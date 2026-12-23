"""Independent libm evaluation of all Silvera-Goldman knots."""
from pathlib import Path
import math, struct, subprocess, sys
def verify(exe):
    buf=subprocess.check_output([exe],timeout=120)
    assert len(buf)==15401*8
    errors=[]
    for i,(v,) in enumerate(struct.iter_unpack('<d',buf)):
        x=(1.5+i*.0025)/.529177210544
        expected=315775.0248*(math.exp(1.713-1.5671*x-.00993*x*x)
            -(12.14/x**6+215.2/x**8+4813.9/x**10-143.1/x**9)*math.exp(-max(0.,8.248/x-1)**2))
        assert math.isfinite(v)
        errors.append(abs(expected-v)/(1+abs(expected)))
    print('SG: 15401 rows, max scaled error',max(errors))
    assert max(errors)<5.e-12
    return buf
if __name__=='__main__':
    data=verify(sys.argv[1])
    assert data==(Path(__file__).resolve().parents[1]/"para/sg.bin").read_bytes()
    if len(sys.argv)>2:
        assert data==verify(sys.argv[2])
