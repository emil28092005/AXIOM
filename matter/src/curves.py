from pathlib import Path
import csv, sys, math
with open(sys.argv[1],newline="") as f:
    rows=list(csv.DictReader(f))
if len(rows)!=501: raise ValueError("Invalid H2 grid")
with open(sys.argv[2],"w") as f:
    for i, row in enumerate(rows):
        if abs(.25+.01*i-float(row["R_A"]))>1e-10: raise ValueError("Invalid H2 distance")
        s=float(row["singlet_eV"])
        t=float(row["triplet_eV"])
        if not math.isfinite(s+t): raise ValueError("Invalid H2 potential")
        print("{"+s.hex()+","+t.hex()+"},",file=f)
