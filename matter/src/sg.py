from pathlib import Path
import math, struct, sys
data=Path(sys.argv[1]).read_bytes()
if len(data)!=8*15401: raise ValueError('bad SG table size')
with open(sys.argv[2],'w', encoding='ascii') as out:
    for (v,) in struct.iter_unpack('<d',data):
        if not math.isfinite(v): raise ValueError('bad SG sample')
        print(v.hex()+',',file=out)
