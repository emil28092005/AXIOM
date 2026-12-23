"""Standalone tests for the 1D nuclear Schrödinger solver, no numpy required."""
import csv
import math
from pathlib import Path
import struct
import subprocess
import sys

step = 0.01
masses = [52.19842464489176, 69.58638307865205, 104.34504241945712]
hbar = 0.6582119569509067
cm = 8065.54393734921
radii = [.25 + j * step for j in range(501)]


def levels(potential):
    raw = subprocess.check_output([sys.argv[1]], input=struct.pack('<501d', *potential), timeout=60)
    assert len(raw) == 3 * 6 * 502 * 8
    rows = list(struct.iter_unpack('<502d', raw))
    bands = []
    for j, mu in enumerate(masses):
        block = rows[6*j:6*j+6]
        assert min(potential) < block[0][0] < block[-1][0] < 0
        bands.append((block[1][0] - block[0][0]) * cm)
        for v, row in enumerate(block):
            e, u = row[0], row[1:]
            assert all(map(math.isfinite, row))
            assert u[0] == u[-1] == 0.
            assert abs(step * sum(x*x for x in u) - 1.) < 2e-10
            # Ignore roundoff noise in tails where psi vanishes.
            signs = [x > 0 for x in u if abs(x) > 1e-7]
            assert sum(a != b for a, b in zip(signs, signs[1:])) == v
            if v:
                assert e > block[v-1][0]
            for prev in block[:v]:
                assert abs(step * sum(a*b for a, b in zip(u, prev[1:]))) < 1e-8
            s = [2 * mu * step**2 * (x - e) * a / hbar**2 for x, a in zip(potential, u)]
            err = max(abs(u[k-1] - 2*u[k] + u[k+1] -
                          (s[k-1] + 10*s[k] + s[k+1])/12) for k in range(1, 500))
            assert err < 1e-8, err
    assert bands[0] > bands[1] > bands[2]
    return bands, rows


# Analytic harmonic well far from both boundaries, in the solver's energy range.
bands, states = levels([-4 + 1.5 * (r - 2.75)**2 for r in radii])
for j, mass in enumerate(masses):
    hw = hbar * math.sqrt(3. / mass)
    for v in range(6):
        assert abs(states[6*j+v][0] + 4 - hw * (v + .5)) < 3e-6

with (Path(__file__).parents[1] / 'quantum' / 'curves.csv').open() as f:
    reader = csv.reader(f)
    headers = next(reader)
    grid = list(zip(*[list(map(float, row)) for row in reader]))
assert len(grid) == 4 and len(grid[0]) == 501
assert all(abs(x-y) < 1e-12 for x, y in zip(grid[0], radii))
for curve, want, name in zip(grid[1:], [[4145.52, 3618.07, 2981.41],
                                         [4166.77, 3636.71, 2996.97],
                                         [4163.21, 3633.45, 2994.10]], headers[1:]):
    bands, states = levels(curve)
    assert all(abs(expected - value) < .02 for expected, value in zip(want, bands)), bands
    print(name, 'fundamentals / cm^-1', *bands)
if len(sys.argv) > 2:
    table = subprocess.check_output([sys.argv[2]], timeout=120)
    bands, _ = levels([row[4] for row in struct.iter_unpack('<16d', table[:501*128])])
    assert all(abs(x-y) < .02 for x, y in zip(bands, [4764.96, 4153.82, 3418.38])), bands
    print('STO-3G fundamentals / cm^-1', *bands)
