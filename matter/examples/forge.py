"""Build a playable sample from 64 protons and 64 electrons, without reading any saved simulation."""
from argparse import ArgumentParser
import csv
import json
import math
import secrets
from pathlib import Path
import statistics
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from axiom import Cryo, World
from crystal import SCHEDULE, trajectory
from prepare import feed


def cluster(base,journal=None):
    # Independent ground-state measurement of the first four H2 molecules.
    with World.load(base / 'feed' / '0.axm') as w, w.ground() as q:
        with (base / 'cluster.csv').open('w', newline='') as f:
            out = csv.writer(f, lineterminator='\n')
            out.writerow(['block', 'measured', 'block_K', 'mean_K', 'block_sem_K', 'distance_A'])
            for _ in range(q.run(0).warmup + 40):
                e = q.run()
                if journal:
                    journal.cluster(e)
                out.writerow([e.blocks, e.measured, e.block_K, e.mean_K, e.sem_K, e.mean_distance])
        print(f'4 H2, J=0, T=0   E/kB={e.mean_K:.5f} K    block SEM={e.sem_K:.5f} K', flush=True)
        return dict(molecules=4, energy_K=e.mean_K, block_sem_K=e.sem_K, mean_distance_A=e.mean_distance)


def inspect(base, carry=False):
    # Read the files back through the same ABI that Godot uses.
    result = {}
    labels = None
    for name in ('joined' if carry else 'random', 'crystal', 'heated'):
        with Cryo.load(base / (name+'.axq')) as q:
            s = q.sample
            ids = (list(s.proton), list(s.electron))
            if labels is None:
                labels = ids
            if (not s.traced or labels != ids
                    or any(sorted(group) != list(range(1, 65)) for group in ids)):
                raise ValueError(f'Particle inventory changed at {name}')
            result[name] = dict(temperature_K=s.temperature, bragg=s.bragg, q6=s.q6,
                                energy_per_molecule_K=s.energy_K, radius_A=s.radius_A)
    with (base / 'cycle.csv').open() as f:
        rows = list(csv.DictReader(f))
    for stage, name in [(4, 'crystal'), (5, 'heated')]:
        window = [r for r in rows if int(r['stage']) == stage][-10:]
        if len(window) != 10:
            raise ValueError('Missing end of a temperature stage')
        means = {k: statistics.mean(float(r[k]) for r in window) for k in ('bragg', 'q6')}
        result[name]['last_ten'] = means
        result[name]['fcc_signal'] = min(means.values()) > .35
    return result


def generate(base, jobs, seed, beads, density, grow=0, plan=None, journal=None, carry=False):
    rows = feed(base / 'feed', jobs, base / 'hydrogen.axr', plan, journal)
    cells = [r[0] for r in rows]
    energy = cluster(base,journal)
    print('Packing H2 centres with their measured velocities.' if carry else
          'Independent bulk sample at prescribed density and J=0. Random positions.', flush=True)
    controller={}
    trajectory(base/'feed', base, seed, density, beads, gases=[r[3] for r in rows],
               grow=grow, controller=controller, journal=journal, carry=carry)
    stages = inspect(base,carry)
    report = dict(protons=64, electrons=64, photons=sum(len(r[1]) for r in rows), molecules=32,
                  radiation_eV=sum(c[4] for c in cells), thermal_exchange_eV=sum(c[6] for c in cells),
                  max_cell_isolated_drift_eV=max(c[7] for c in cells), cluster=energy,
                  bulk=dict(seed=seed, beads=beads, number_density_A3=density, fcc_initial=False,
                            schedule_K_sweeps=SCHEDULE, samples=stages))
    if carry:
        report['motion']=json.loads((base/'motion.json').read_text())
    if plan is not None:
        report['cell_seeds']=[dict(gas=g,md=m) for g,m in plan]
        report['cell_intervals']=[r[4][-1][1] for r in rows]
    if grow:
        report['bulk']['controller'] = controller
        report['bulk']['actual_schedule_csv'] = 'growth.csv'
        report['bulk']['base_schedule_K_sweeps'] = report['bulk'].pop('schedule_K_sweeps')
    (base / 'summary.json').write_text(json.dumps(report, indent=2, allow_nan=False)+'\n')
    return report


def to_millimetres(base, report, journal=None):
    # Continue the cold result. Never load the bundled pressure table.
    from isotherm import release
    from echo import run, MASS
    with Cryo.load(base/'crystal.axq') as q:
        start = q.checkpoint()
    release(start, base, journal)
    with (base/'medium.axv').open() as fp:
        row=next(csv.DictReader(fp))
    density = MASS*1000/float(row['molar_cm3'])
    bulk = float(row['bulk_modulus_MPa'])
    with (base/'locations.csv').open('w',newline='') as fp:
        log=csv.writer(fp,lineterminator='\n')
        log.writerow(['pressure_MPa','target_x','target_y','distance_A','distance_B','distance_C',
                      'estimated_x','estimated_y','error_mm'])
        error=run(row,[(125,85)],log,base)
    with Cryo.load(base/'expanded.axq') as q, Cryo.from_checkpoint(start) as source:
        a, b = q.sample, source.sample
        if list(a.proton)!=list(b.proton) or list(a.electron)!=list(b.electron):
            raise ValueError('Capture labels changed during pressure measurement')
        report['expanded']=dict(temperature_K=a.temperature, beads=a.beads, bragg=a.bragg, q6=a.q6,
                                pressure_MPa=float(row['pressure_target_MPa']),
                                molar_cm3=float(row['molar_cm3']),density_kg_m3=density,bulk_MPa=bulk,
                                measured_sweeps=int(row['measured_sweeps']))
    report['echo']=dict(compression_speed_m_s=math.sqrt(bulk*1.e6/density),error_mm=error)
    (base/'summary.json').write_text(json.dumps(report,indent=2,allow_nan=False)+'\n')


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path, help='New directory for all results')
    parser.add_argument('--grow', type=int, nargs='?', const=12, default=None, metavar='CYCLES',
                        help='Repeat on the same sample until ordered twice (1..48 cycles, default 12). '
                             'Uses a fresh random bulk seed unless --seed is provided.')
    parser.add_argument('--echo', action='store_true',
                        help='NPT at 4.2 K and three acoustic measurements. Implies --fine unless --grow.')
    parser.add_argument('--fine', action='store_true', help='64 time slices, default seed 9')
    parser.add_argument('--seed', type=int, help='Bulk seed. A different outcome is possible.')
    parser.add_argument('--jobs', type=int, default=3, choices=range(1, 9), help='Parallel atomic cells')
    parser.add_argument('--density', type=float, default=.0315, help='Molecules per cubic Angstrom')
    parser.add_argument('--verify', action='store_true', help='Also require the reference ordering and melting signals')
    args = parser.parse_args()
    if args.grow is not None and not 1<=args.grow<=48:
        parser.error('Choose 1 to 48 cycles')
    if args.seed is not None and not 0<=args.seed<1<<64:
        parser.error('Seed must fit an unsigned 64-bit integer')
    if not .018<=args.density<=.034:
        parser.error('Use density 0.018 to 0.034 molecules/A^3')
    if args.echo and not args.grow:
        args.fine = True
    seed = args.seed
    if seed is None:
        seed = secrets.randbits(32) if args.grow else (9 if args.fine else 7)
    beads = 64 if args.fine else 16
    if args.out.exists():
        parser.error('Output directory already exists. Choose a new name.')
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.out.parent, prefix='.axiom-') as tmp:
        base = Path(tmp)/'run'
        print(f'Bulk seed {seed}   P={beads}   density={args.density}',flush=True)
        report = generate(base, args.jobs, seed, beads, args.density,args.grow or 0)
        reached=not args.grow or report['bulk']['controller']['confirmed']
        if args.echo and reached:
            to_millimetres(base, report)
        base.rename(args.out)
    states = report['bulk']['samples']
    ordered = states['crystal']['fcc_signal']
    print('Cold sample:', 'FCC signal' if ordered else 'weak FCC signal', args.out/'crystal.axq')
    if not reached:
        print('No confirmed order before the limit. The final cold and hot states were saved. '
              'See growth.csv for every decision.',file=sys.stderr)
        return 2 if args.verify else 0
    print('Reheated sample:', args.out/'heated.axq')
    if args.echo:
        print('Measured material:', args.out/'medium.axv')
        if args.verify and (report['echo']['error_mm']>.2 or report['expanded']['q6']<.35
                            or not 19.<report['expanded']['molar_cm3']<25.5):
            print('Outside pressure or echo bounds. Measurements retained.', file=sys.stderr)
            return 2
    if args.verify and not (report['photons'] == 64 and report['max_cell_isolated_drift_eV'] < .005
                            and abs(report['cluster']['energy_K'] + 27.59) < .5
                            and states['random']['bragg'] < .2 and ordered
                            and states['heated']['last_ten']['bragg'] < .2):
        print('Outside the reference thresholds. All measurements have been retained.', file=sys.stderr)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
