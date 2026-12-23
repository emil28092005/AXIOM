"""Run the native Rattle worker on any reciprocal lines through a 96-centre AXP file."""
from argparse import ArgumentParser
import csv
import math
import os
from pathlib import Path
import statistics
import struct
import subprocess
import sys

from inspect96 import centroids, check, compare, intensity, load, records

LINES = [(4, 2), (0, 0), (0, 4), (4, -2), (2, 2)]
HEADER = ['h', 'k', 'l', 'centroid_intensity', 'mean_slice_intensity', 'slice_stddev']


def scan(path, lines=LINES, verify=False):
    program = os.environ.get('AXIOM_DETECTOR', str(Path(__file__).resolve().parents[1]/'bin/detector-rt'))
    box, planes, *_ = load(path)
    views = [centroids(planes), *planes]
    packet = struct.Struct('<293d')
    fmt = struct.Struct('<13d')
    peak = 0.
    for h, k in lines:
        check(-12 <= h <= 12 and -12 <= k <= 12, 'indices out of range')
        data = bytearray()
        for sites in views:
            data.extend(packet.pack(*box, h, k, *(x for point in sites for x in point)))
        job = subprocess.run([program], input=data, capture_output=True, timeout=90, check=True)
        check(len(job.stdout) == len(views)*fmt.size, 'unexpected Rattle output size')
        for l, row in enumerate(zip(*fmt.iter_unpack(job.stdout)), -6):
            check(all(0 <= v <= 1+1.e-11 for v in row), 'non-physical intensity')
            if verify:
                for values, measured in zip(views, row):
                    peak = max(peak, abs(intensity(box, values, (h, k, l))-measured))
                check(peak < 1.e-10, 'Rattle disagrees with direct sum')
            yield [h, k, l, row[0], statistics.fmean(row[1:]), statistics.pstdev(row[1:])]
    if verify:
        print(f'Rattle, {len(planes)} slices   max difference from Python {peak:.4g}', file=sys.stderr)


def adaptive_line(path):
    """Strongest extra line on the first reciprocal shell, in the cell basis."""
    L, planes, *_ = load(path)
    centres = centroids(planes)
    radius = math.sqrt(1.5) / (math.prod(L)*math.sqrt(2)/len(centres))**(1/3)
    X, Y, Z = (math.floor(1.12*radius*d) for d in L)
    peaks = []
    for h in range(X+1):
        for k in range(-Y if h else 0, Y+1):
            if (h,k) in LINES:
                continue
            for l in range(-min(6,Z), min(6,Z)+1):
                length = math.hypot(*(x/d for x,d in zip((h,k,l), L)))
                if abs(length-radius) <= .12*radius:
                    peaks.append((-intensity(L, centres, (h,k,l)), h, k, l))
    _, h, k, _ = min(peaks)
    return (h,k)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('file', type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--adaptive', action='store_true', help='include the strongest extra line')
    mode.add_argument('--line', type=int, nargs=2, metavar=('H','K'), action='append',
                        help='choose one or more lines (-12 to +12)')
    parser.add_argument('--verify', action='store_true', help='check every slice by direct summation')
    parser.add_argument('--compare', type=Path, help='compare to a CSV exported by AXIOM')
    arg = parser.parse_args()
    lines = arg.line or LINES
    if arg.adaptive:
        lines = [*lines, adaptive_line(arg.file)]
    if any(abs(q)>12 for line in lines for q in line):
        parser.error('h and k must be between -12 and 12')
    table = list(scan(arg.file, lines, arg.verify))
    if arg.compare:
        data = records(arg.compare)
        check(len(data)==len(table),'line count')
        for source, row in zip(data, table):
            for name, value in zip(HEADER, row):
                compare(source[name],value,name)
        print(f'Compared {len(table)} detector readings',file=sys.stderr)
    output = csv.writer(sys.stdout,lineterminator='\n')
    output.writerow(HEADER)
    output.writerows(table)


if __name__ == '__main__':
    main()
