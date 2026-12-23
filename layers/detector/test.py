"""Exercise the native Rattle reciprocal-line worker without Qt or Vulkan."""
import math
from pathlib import Path
import random
import struct
import subprocess
import sys


def run(program):
    rng = random.Random(1601)
    feed, expected = bytearray(), []
    fmt = struct.Struct('<293d')
    for n in range(50):
        box = [rng.uniform(10., 32.) for _ in range(3)]
        h, k = (0, 0) if n < 3 else (rng.randint(-12, 12), rng.randint(-12, 12))
        points = [tuple(rng.uniform(-2.2, 2.2) * b for b in box) for _ in range(96)]
        if n == 0:
            points = [points[0]] * 96
        if n == 1:
            points = [(x, y, (i % 6) * box[2] / 6) for i, (x, y, _) in enumerate(points)]
        feed.extend(fmt.pack(*box, h, k, *(x for point in points for x in point)))
        for l in range(-6, 7):
            angles = [math.tau * (h*x/box[0] + k*y/box[1] + l*z/box[2]) for x, y, z in points]
            amp = complex(math.fsum(map(math.cos, angles)), math.fsum(map(math.sin, angles)))
            expected.append(abs(amp/96)**2)
    result = subprocess.run([program], input=feed, check=True, stdout=subprocess.PIPE, timeout=30)
    actual = struct.unpack(f'<{len(expected)}d', result.stdout)
    largest = max(abs(a - b) for a, b in zip(expected, actual))
    if largest > 1e-11 or not all(0 <= v <= 1+1e-11 for v in actual):
        raise ValueError(f'Inconsistent Rattle signal, max error {largest}')
    broken = [feed[:-1], feed[:15]]
    for index, value in [(0, 0.), (3, 13.), (25, math.nan), (292, math.inf)]:
        row = feed[:fmt.size]
        struct.pack_into('<d', row, index*8, value)
        broken.append(row)
    for i, data in enumerate(broken):
        test = subprocess.run([program], input=data, timeout=5, stdout=subprocess.PIPE)
        if test.returncode != (1 if i < 2 else 2):
            raise ValueError('Bad packet accepted or reader crashed')
    print(f'Rattle detector   {len(expected)} values   max error {largest:.3g}   malformed inputs rejected')


if __name__ == '__main__':
    run(Path(sys.argv[1]).resolve())
