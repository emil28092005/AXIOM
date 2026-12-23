"""Stress the saved cluster under four combinations of temperature and LOD."""
from concurrent.futures import ThreadPoolExecutor
import math
import struct
import subprocess
import sys
from pathlib import Path

packet = struct.Struct('<1168d')
xyz = (Path(__file__).resolve().parent.parent/'sample/water.xyz').read_text().splitlines()
n = int(xyz[0])


def experiment(case):
    temp, radius = case
    with subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        s = [0.] * 1168
        s[:5] = [n//3, 1000, radius, (7.2*(n//3))**(1/3)+.8, temp]
        for j in range(n):
            s[16+6*j:19+6*j] = map(float, xyz[j+2].split()[1:])
        lengths = []
        for _ in range(40):
            proc.stdin.write(packet.pack(*s))
            proc.stdin.flush()
            s = packet.unpack(proc.stdout.read(packet.size))
            assert all(math.isfinite(x) for x in s)
            for i in range(16, 16+6*n, 18):
                for h in [6, 12]:
                    lengths.append(math.dist(s[i:i+3], s[i+h:i+h+3]))
        assert min(lengths) > .65 and max(lengths) < 1.45
        return f"10 ps, T bath {temp} K, radius {radius}, sampled O-H range {min(lengths):.7f} – {max(lengths):.7f} Å"


with ThreadPoolExecutor(max_workers=4) as pool:
    for line in pool.map(experiment, [(t, r) for t in (80, 500) for r in (3.5, 0)]):
        print(line, flush=True)
