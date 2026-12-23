"""Generate a private C++ initializer from the checked force tables."""
from pathlib import Path
import math, struct, sys
data = Path(sys.argv[1]).read_bytes()
if len(data)!=64*8961: raise ValueError('invalid radial file length')
with open(sys.argv[2], 'w', encoding='ascii') as out:
    for row in struct.iter_unpack('<4d',data):
        if not all(map(math.isfinite,row)): raise ValueError('invalid radial knot')
        out.write('{'+','.join(float.hex(x) for x in row)+'},\n')
