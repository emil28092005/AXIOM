"""Audit driven samples and reproduce the transition with the exported game API."""
import argparse
from collections import Counter
import math
from pathlib import Path
import struct
import tempfile
import zlib

from inspect96 import check, compare, records, verify, neighborhoods
from verify96 import ROOT, frames, kind
from slip import Drive

MASS = 2.01565006446*103.64269652680505
KB = 8.617333262145e-5


def invalid(call, *args):
    try:
        call(*args)
    except (ValueError, IndexError):
        return
    raise AssertionError(f'Expected an error from {call}')


def smooth(t):
    x = max(0., min(t, 1.))
    return x*x*(3-2*x)


def audit(d, root, angle, full):
    origin = d.origin
    check((len(d), d.remaining, d.settings, origin.seed) == (241, 0, (2, angle, 3), 42), 'control')
    check(Counter(origin.layer) == dict.fromkeys(range(1, 7), 16), 'layer membership')
    box = tuple(origin.box)
    for name in ('proton', 'electron'):
        parents = [int(row[name+'_'+s]) for row in records(root/'parents.csv') for s in 'ab']
        check(parents == list(getattr(origin, name)), f'wrong {name} assignment')
    check((root/'quench.axp').read_bytes() == (ROOT/'mix/quench.axp').read_bytes(), 'wrong start')
    check((root/'plan.txt').read_text().split()[-1] == 'drive', 'branch missing')
    rows = records(root/'drive.csv')
    check(len(rows) == len(d), 'drive journal length')
    initial = d[0]
    base = initial.kinetic_eV + initial.potential_eV
    a = math.radians(angle)
    for i, f in enumerate(d):
        t = i*10
        check(t == f.elapsed_fs == f.time_fs and f.refinement == 0, 'clock')
        check(not t or (f.angle_deg, f.strength, f.layer) == (angle, 3, 2), 'force settings')
        row = rows[i]
        check(f.pattern == row['sequence'], 'stack code')
        for k, s in row.items():
            if k != 'sequence':
                compare(s, getattr(f, {'pulse_fs':'elapsed_fs', 'stiffness':'strength'}.get(k, k)), k)
        speed = [tuple(v) for v in f.velocity]
        check(max(abs(math.fsum(col)) for col in zip(*speed)) < 1e-10, 'momentum drift')
        kinetic = .5*MASS*math.fsum(x*x for v in speed for x in v)
        compare(kinetic, f.kinetic_eV, 'kinetic energy')
        compare(kinetic/(142.5*KB), f.temperature_K, 'thermal degrees of freedom')
        pos = [tuple(v) for v in f.position]
        for j, (now, before) in enumerate(zip(zip(*pos), zip(*initial.position))):
            if j == 2:
                break
            dx = math.fsum(math.remainder(x-y, box[j])*(1/16 if g == 2 else -1/80)
                           for x, y, g in zip(now, before, origin.layer))
            compare(dx, (f.dx_A, f.dy_A)[j], 'layer offset')
        target = box[0]*smooth((t-100)/800)/math.sqrt(48)
        compare(f.goal_x_A, target*math.cos(a), 'x target')
        compare(f.goal_y_A, target*math.sin(a), 'y target')
        k = .4*smooth(t/100)*smooth((1100-t)/200)
        trap = 8*k*((f.dx_A - f.goal_x_A)**2 + (f.dy_A - f.goal_y_A)**2)
        compare(trap, f.trap_eV, 'restraint energy')
        compare(kinetic + f.potential_eV + trap - f.work_eV - f.heat_eV - base, f.drift_eV,
                'first law')
        check(abs(f.drift_eV) < 8e-6, 'work balance')
        if t > 1100:
            check(f.trap_eV == 0 and f.work_eV == d[110].work_eV, 'residual force')
        if t > 2000:
            check(f.heat_eV == d[200].heat_eV and abs(f.drift_eV-d[200].drift_eV)<2e-6,
                  'isolated interval')
        if full or i%20 == 0:
            c = neighborhoods(box, pos)
            check((c['hcp'], c['fcc']) == (f.hcp, f.fcc), 'drive environment')
    # The first quantum frame must contain the displaced centres, rescaled
    # to the lower density, with all beads initially on top of each other.
    with (root/'frames'/'03-0000.xyz').open() as fp:
        check(int(fp.readline()) == 96, 'projection size')
        label = fp.readline()
        check('step=0 stage=quantum' in label, 'projection frame')
        sides = [float(label.split('"')[1].split()[j]) for j in (0, 4, 8)]
        compare(96/math.prod(sides), .0315, 'initial path density')
        for p in d[-1].position:
            body = tuple(float(x) for x in fp.readline().split()[1:7])
            projected = tuple(u*end/start for u, start, end in zip(p, box, sides))
            check(math.dist(body, projected*2) < 1e-8, 'input to quantum stage differs from pulse')
    stats = verify(root)
    err = frames(root)
    expected = 'hcp' if angle == 90 else 'fcc'
    check(stats['states'][-1][expected] == 96 and stats['states'][2][expected] == 0, 'cooling')
    print(f"{angle}°   {d[-1].pattern}   work {d[-1].work_eV:.6f} eV   "
          f"{stats['density_kg_m3']:.4f} kg/m³   maximum echo error {err:.5f} mm", flush=True)


def exercise(tmp, a):
    folder = ROOT/f'shift-{a}'
    with Drive(ROOT/'mix') as d, Drive(folder) as saved:
        invalid(d.undo)
        invalid(d.branch, tmp/'no-data')
        invalid(d.push, 1, 120)
        invalid(d.push, 0, 90)
        invalid(d.push, 2, 90, 4)
        invalid(d.step, -1)
        invalid(d.step, 1, 3)
        invalid(d.__getitem__, -2)
        check(d.settings == (0, 0, 0), 'initial settings')
        d.push(2, a)
        d.save(tmp/'старт.axd')
        d.undo()
        d.restore(tmp/'старт.axd')
        check(d.settings == (2, a, 3) and d.remaining == 240, 'zero-time checkpoint')
        invalid(d.push, 2, a)
        d.step(53)
        invalid(d.branch, tmp/'partial')
        d.save(tmp/'часть.axd')
        invalid(d.save, tmp/'часть.axd')
        d.step(300)
        end = bytes(d[-1])
        check(end == bytes(saved[-1]) and all(bytes(f) == bytes(s) for f, s in zip(d, saved)),
              'trajectory does not reproduce')
        d.undo()
        check(len(d) == 1 and not d.remaining, 'undo complete pulse')
        d.restore(tmp/'часть.axd')
        check(d.remaining == 187 and bytes(d.step(187)) == end, 'interrupted trajectory')
        d.push(5, -30, 1)
        d.step(3, 1)
        d.save(tmp/'продолжение.axd')
        continuation = bytes(d.step(237, 1))
        d.restore(tmp/'продолжение.axd')
        check(bytes(d.step(240, 1)) == continuation and len(d) == 481, 'second pulse')
        d.undo()
        check(bytes(d[-1]) == end, 'undo second pulse')
        d.branch(tmp/'ветка')
        invalid(d.branch, tmp/'ветка')
        for file in ('drive.axd', 'drive.csv', 'plan.txt', 'quench.axp','parents.csv'):
            check((tmp/'ветка'/file).read_bytes() == (folder/file).read_bytes(), 'export ' + file)
        raw = bytearray((tmp/'часть.axd').read_bytes())
        for data in (raw[:-24], raw[:80]+b'!'+raw[81:]):
            (tmp/'corrupt').write_bytes(data)
            invalid(d.restore, tmp/'corrupt')
        # Recompute the file CRC to exercise validation beyond transport checks.
        for off, fmt, value in [(16, 'I', 0), (24, 'i', 4), (36, 'i', 0), (40+4736+32, 'B', 1),
                                (40+4736+40, 'd', math.nan), (40+128, 'd', 1.23456789)]:
            data = bytearray(raw)
            struct.pack_into('<'+fmt, data, off, value)
            struct.pack_into('<I', data, len(data)-4, zlib.crc32(data[:-4]))
            (tmp/'corrupt').write_bytes(data)
            invalid(d.restore, tmp/'corrupt')
            check(bytes(d[-1]) == end, 'bad restore mutated the world')
        with Drive(ROOT/'free') as other:
            invalid(other.restore, tmp/'часть.axd')
    invalid(d.step)


def trials():
    table = records(ROOT/'study/velocities.csv')
    check(len(table)==64, 'velocity sample count')
    for a, distribution in [('90', dict(hcp=32)), ('150', dict(fcc=7, hcp=1, mixed=21, unresolved=3))]:
        runs = [r for r in table if r['angle_deg']==a]
        check([int(r['seed']) for r in runs] == list(range(43,75)), 'velocity streams')
        check(Counter(kind(r['sequence']) for r in runs) == distribution, 'velocity outcomes')
        check(all(float(r['peak_error_eV']) < .0001 for r in runs), 'energy balance')
        refined = [r for r in records(ROOT/'study/resolution.csv') if r['angle_deg']==a]
        check([float(r['dt_fs']) for r in refined] == [.5, .25, .125], 'refinements')
        errors = [float(r['peak_error_eV']) for r in refined]
        check(errors[0] > errors[1] > errors[2] and errors[0] > 12*errors[2], 'convergence')
        check(all(int(r['hcp' if a=='90' else 'fcc']) == 96 for r in refined), 'refined motifs')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--all', action='store_true', help='classify every frame independently')
    args = parser.parse_args()
    for a in (90, 150):
        root = ROOT/f'shift-{a}'
        with Drive(root) as d:
            audit(d, root, a, args.all)
        with tempfile.TemporaryDirectory() as tmp:
            exercise(Path(tmp), a)
    trials()
    print('Both branches, 482 snapshots, 64 velocity trials, refinement, undo and rejection checks OK')


if __name__ == '__main__':
    main()
