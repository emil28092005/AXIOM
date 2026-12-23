"""Feed a quantum sample from eight H2 cells, cool it and warm it back up."""
from argparse import ArgumentParser
import csv
from contextlib import ExitStack
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import statistics
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from axiom import Cryo, Plasma, World

SCHEDULE = ((60,250), (35,550), (27,1000), (21,500), (60,900))
METRICS = ['bragg', 'q6', 'energy_K', 'kinetic_K', 'thermo_K', 'pressure_MPa', 'radius_A',
           'moves', 'bridges']


def load_feed(folder, stack, gases=None):
    cells, inventory = [], []
    if gases is None:
        with (folder/'cells.csv').open() as fp:
            seeds={int(r['cell']):int(r['gas_seed']) for r in csv.DictReader(fp)}
    for i in range(8):
        cells.append(stack.enter_context(World.load(folder / f'{i}.axm')))
        if gases is None:
            g = Plasma(seed=seeds[i])
            while g.state.atoms < 8:
                g.event()
        else:
            g = gases[i]
        inventory.append(g)
    return cells, inventory


def trajectory(folder, out, seed=7, density=.0315, beads=16, refine=False, gases=None,
               grow=0, controller=None, journal=None, carry=False):
    if grow and refine:
        raise ValueError('Refine after growth on a separate trajectory')
    with ExitStack() as stack:
        cells, inventory = load_feed(folder, stack, gases)
        if carry:
            from join import joined
            q = stack.enter_context(joined(cells,inventory,out,density,beads,seed,journal))
        else:
            q = stack.enter_context(Cryo(60, beads, density, seed, False, cells, inventory))
        initial = q.sample
        if sorted(initial.proton) != list(range(1,65)) or sorted(initial.electron) != list(range(1,65)):
            raise ValueError('Incomplete inventory')
        with (folder / 'lineage.csv').open() as f:
            lineage = list(csv.DictReader(f))
            for col, values in [('proton', initial.proton), ('captured_electron', initial.electron)]:
                if [int(m[col+'_'+a]) for m in lineage for a in ('a','b')] != list(values):
                    raise ValueError(f'Inconsistent input {col} labels')
        fp = stack.enter_context((out / 'cycle.csv').open('w', newline=''))
        xyz = stack.enter_context((out / 'centres.xyz').open('w'))
        data = csv.writer(fp, lineterminator='\n')
        data.writerow(['stage', 'total_sweeps', 'stage_sweeps', 'temperature_K', 'density_A^-3',
                       'seed', 'beads'] + METRICS)
        total = 0
        # The controller observes only the final 100 sweeps of a stage.
        # It never moves sites or rewinds a failed run.
        if grow:
            log = stack.enter_context((out / 'growth.csv').open('w', newline=''))
            control = csv.writer(log, lineterminator='\n')
            control.writerow(['cycle','stage','temperature_K','total_sweeps','mean_bragg','mean_q6',
                              'seed','density_A3','beads','decision'])

        def record(stage):
            s = q.sample
            if journal and stage<=4 and total%50==0:
                journal.sample(s,total)
            data.writerow([stage, total, s.sweeps, s.temperature, density, seed, s.beads] +
                          [getattr(s, m) for m in METRICS])
            L = s.box
            xyz.write('32\n')
            xyz.write(f'Lattice="{L} 0 0 0 {L} 0 0 0 {L}" Properties=species:S:1:pos:R:3:protons:I:2 '
                      f'sweeps={total} temperature={s.temperature} role=para-H2_centroid\n')
            for i, p in enumerate(s.centroid):
                xyz.write(f'X {p.x:.9f} {p.y:.9f} {p.z:.9f} {s.proton[2*i]} {s.proton[2*i+1]}\n')
            return s
        schedule = list(SCHEDULE)
        if refine:
            schedule = schedule[:4] + [(21, 1000), (21, 1000), (21, 1200)]
        record(0)
        q.save(out / ("joined.axq" if carry else "random.axq"))
        def phase(stage, t, count):
            nonlocal total
            q.bath(t)
            if refine and stage > 4:
                q.refine()
            tail = []
            for n in range(count//10):
                q.step(10)
                total += 10
                s = record(stage)
                if n>=count//10-10:
                    tail.append((s.bragg,s.q6))
            print(f'T={t} K   P={s.beads}   sweep={total}   I111={s.bragg:.5f}   '
                  f'Q6={s.q6:.5f}   Rg={s.radius_A:.4f} A', flush=True)
            return s, tuple(map(statistics.mean,zip(*tail)))

        if grow:
            accepted = False
            for cycle in range(1,grow+1):
                print(f'Cycle {cycle}/{grow}   bulk seed {seed}',flush=True)
                def review(stage, temperature, means, action):
                    control.writerow([cycle, stage, temperature, total, *means, seed, density, beads, action])
                    log.flush()
                for stage,(temp,n) in enumerate(SCHEDULE[:4],1):
                    s, means = phase(stage,temp,n)
                    if stage<4:
                        review(stage,temp,means,'cool')
                candidate=min(means)>.35
                if candidate:
                    review(4,21,means,'hold')
                    s, means=phase(4,21,500)
                    accepted=min(means)>.35
                review(5 if candidate else 4,21,means,'confirmed' if accepted else
                       'heat' if cycle<grow else 'limit')
                if accepted:
                    break
            q.save(out / 'crystal.axq')
            if controller is not None:
                controller.update(cycles=cycle, limit=grow, confirmed=accepted, cold_sweeps=total)
            s,_=phase(5,*SCHEDULE[-1])
            q.save(out / 'heated.axq')
        else:
            for stage, (t, count) in enumerate(schedule, 1):
                s,_=phase(stage,t,count)
                if stage==4:
                    q.save(out / 'crystal.axq')
                if stage==len(schedule):
                    q.save(out / ('refined.axq' if refine else 'heated.axq'))
        return s


def replica(key):
    seed, density, beads, extended = key
    with Cryo(60, beads, density, seed) as q:
        def finish(t,n):
            q.bath(t)
            q.step(n-100)
            vals = []
            for _ in range(10):
                q.step(10)
                s = q.sample
                vals.append((s.bragg, s.q6, s.energy_K, s.pressure_MPa))
            return tuple(map(statistics.mean, zip(*vals)))
        row = tuple(x for t,n in SCHEDULE for x in finish(t,10000 if extended and t==27 else n))
    return (seed, density, beads) + row


def survey(out, jobs, extended, fine):
    # This is a finite-schedule formation test, not a phase diagram.
    stages = ['start','warm','cool','cold','reheat']
    grid = [(.0315,16,24), (.0315,32,12)]
    if not extended:
        grid = [(.0261,16,24), (.029,16,16), (.0315,16,24), (.0335,16,24), (.0315,32,12)]
    if fine:
        grid = [(.0315,32,24), (.0335,32,24), (.0315,64,24), (.0335,64,24)]
    keys = [(s,rho,p,extended) for rho,p,count in grid for s in range(1,count+1)]
    filename = 'fine.csv' if fine else ('extended.csv' if extended else 'survey.csv')
    with ThreadPoolExecutor(max_workers=jobs) as pool, (out/filename).open('w', newline='') as fp:
        data = csv.writer(fp, lineterminator='\n')
        data.writerow(['seed','density','beads']+
                      [stage+'_'+m for stage in stages for m in ['bragg','q6','energy_K','pressure_MPa']])
        for r in pool.map(replica, keys):
            data.writerow(r)
            fp.flush()
            print(r[:3], 'cold I111,Q6 =',r[15:17], flush=True)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('feed', type=Path)
    parser.add_argument('out', type=Path)
    parser.add_argument('--seed', type=int, default=7)
    parser.add_argument('--density', type=float, default=.0315)
    parser.add_argument('--beads', type=int, default=16)
    parser.add_argument('--refine', action='store_true')
    control = parser.add_mutually_exclusive_group()
    control.add_argument('--fine', action='store_true', help='Repeat the short schedule with 32 and 64 slices')
    control.add_argument('--extended', action='store_true', help='Compare a longer hold at 27 K')
    parser.add_argument('--survey', action='store_true')
    parser.add_argument('--jobs', type=int, default=1)
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    if args.survey or args.extended or args.fine:
        survey(args.out, args.jobs, args.extended, args.fine)
    else:
        trajectory(args.feed, args.out, args.seed, args.density, args.beads, args.refine)


if __name__ == '__main__':
    main()
