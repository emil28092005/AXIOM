"""Numerical and geometric tests for the standalone AXQ checker."""
from itertools import product
import math
from pathlib import Path
import random
import struct
import tempfile
import unittest
import zlib

import shells


def fcc():
    return [(x/2, y/2, z/2) for x, y, z in product(range(4), repeat=3) if (x+y+z) % 2 == 0]


def hcp():
    # Orthogonal four-site cell with c/a=sqrt(8/3). Use a large interior
    # neighbourhood to avoid imposing cubic periodicity on an hcp lattice.
    h = math.sqrt(3)/2
    pts = []
    for i, j, k in product(range(-2, 3), repeat=3):
        x, y, z = (i+j/2, j*h, k*math.sqrt(8/3))
        pts += [(x, y, z), (x+.5, y+h/3, z+math.sqrt(2/3))]
    return pts


def rotated(p):
    x, y, z = p
    x, y = x*.8-y*.6, x*.6+y*.8
    return (5.+x, y*12/13-z*5/13-2., 1.+y*5/13+z*12/13)


def raw_file(pts, beads=8):
    header = struct.pack('<8sQQIIdd', b'AXQH0001', 42, 17, beads, 0, .032, 10.)
    body = header.ljust(600, b'\0') + b''.join(struct.pack('<3d', *v) * beads for v in pts)
    return body + struct.pack('<I', zlib.crc32(body))


class Neighbors(unittest.TestCase):
    def test_perfect_fcc(self):
        for scale in (.01, .5, 5., 25.):
            xyz = [tuple((a+shift)*scale for a, shift in zip(p, (.21, -.33, 2.67))) for p in fcc()]
            counts, d, gap, labels = shells.analyze(xyz[::-1], 2*scale)
            self.assertEqual(counts, (32, 0, 0))
            self.assertAlmostEqual(d, scale/math.sqrt(2))
            self.assertAlmostEqual(gap, scale-d)

    def test_rotated(self):
        for mode, xyz in [('fcc', [(x,y,z) for x,y,z in product(range(-2,3), repeat=3)
                                        if (x+y+z)%2 == 0]), ('hcp', hcp())]:
            centre = xyz.index((0., 0., 0.))
            self.assertEqual(shells.classify(shells.shell(list(map(rotated, xyz)), centre, 60.)), mode)

    def test_distorted_and_dense(self):
        pts = fcc()
        pts[0] = (.18, .18, .18)
        labels = shells.analyze(pts, 2)[-1]
        self.assertEqual(labels[0], 'other')
        self.assertIn('fcc', labels)
        grid = list(product(range(3), repeat=3))
        self.assertEqual(shells.analyze(grid, 3)[0], (0, 0, 27))
        crowded = fcc()+[(.48, .48, .2)]
        self.assertEqual(shells.classify(shells.shell(crowded, 0, 2.)), 'other')

    def test_images(self):
        # Exhaustive 27-cell oracle for the first 13 radii. Include deliberate
        # off-centre clusters and configurations crossing the periodic boundary.
        rng = random.Random(971)
        for t in (0., .05, 1., 1.):
            points = [(0., .5, .2)] + [tuple((.8+.5*(t+.001)*rng.uniform(-1,1))%1
                                                for _ in range(3)) for _ in range(31)]
            for i, p in enumerate(points):
                expected = sorted(math.dist(p, (x+u, y+v, z+w))
                                  for j, (x, y, z) in enumerate(points) if i != j
                                  for u, v, w in product((-1, 0, 1), repeat=3))
                actual = shells.shell(points, i, 1.)
                for k in range(13):
                    self.assertAlmostEqual(expected[k], actual[k][0], 12)

    def test_file(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/'куб 32.axq'
            pts = [tuple(x*5 for x in p) for p in fcc()]
            valid = raw_file(pts)
            path.write_bytes(valid)
            result = shells.measure(path)
            self.assertEqual(result['fcc'], 32)
            self.assertEqual(result['slice_fcc'], 32.)
            self.assertEqual(result['sites'], 'F'*32)
            self.assertAlmostEqual(result['box_A'], 10.)
            for bad in (b'', valid[:-1], valid[:800]+bytes([77])+valid[801:],
                        raw_file(pts, 4), raw_file([(1., math.nan, 3.)] + pts[1:])):
                path.write_bytes(bad)
                with self.assertRaises(ValueError):
                    shells.load(path)


if __name__ == '__main__':
    unittest.main()
