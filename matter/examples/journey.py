"""From bare protons and electrons to a projected para-H2 cluster."""
import argparse
import csv
import json
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from axiom import Plasma, Recording


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--gas-seed', type=int, default=31)
    parser.add_argument('--cell-seed', type=int, default=1753)
    parser.add_argument('--projector-seed', type=int, default=971)
    parser.add_argument('--population', type=int, default=384)
    parser.add_argument('--tau', type=float, default=.0004)
    parser.add_argument('--blocks', type=int, default=40)
    args = parser.parse_args()
    base = args.folder
    base.mkdir(exist_ok=True, parents=True)
    gas = Plasma(seed=args.gas_seed)
    with (base / 'emission.csv').open('w', newline='') as f:
        out = csv.writer(f)
        out.writerow(['time_s', 'proton_id', 'electron_id', 'photon_eV', 'wavelength_nm'])
        while gas.state.atoms < gas.state.total:
            t = gas.event()
            out.writerow([gas.state.time_s, t.proton, t.electron, t.photon_eV, t.wavelength_nm])
    print(f'{gas.state.time_s:.3f} s, {gas.state.atoms} atoms, {gas.state.radiated_eV:.5f} eV in photons')
    record = Recording('От атомов H к молекулам')
    with gas.confine(seed=args.cell_seed) as w:
        record.append(w)
        for bath, n in [(7, 620), (0, 210)]:
            w.bath(300, bath)
            for _ in range(n):
                w.step(25)
                record.append(w)
        record.save(base / 'hydrogen.axr', view=dict(mode=1, chart=2, numbers=True))
        w.save(base / 'isolated.axm')
        molecules = [(p.first, p.second) for p in w.pairs()]
        print(f'{w.stats.time:.2f} fs, H2 pairs {molecules}, heat {w.stats.heat:.5f} eV')
        if len(molecules) != 4:
            print('The sample still contains free H. Saved the actual state and stopped before projection.')
            return 1
        with w.ground(args.population, args.projector_seed, args.tau) as q:
            warm = q.run(0).warmup
            if args.blocks < 1:
                raise ValueError('Choose a positive number of blocks')
            with (base / 'energy.csv').open('w', newline='') as f:
                out = csv.writer(f)
                out.writerow(['block', 'measured', 'block_K', 'mean_K', 'block_sem_K', 'mean_distance_A'])
                for _ in range(warm + args.blocks):
                    e = q.run()
                    out.writerow([e.blocks, e.measured, e.block_K, e.mean_K, e.sem_K, e.mean_distance])
            with (base / 'separation.csv').open('w', newline='') as f:
                out = csv.writer(f)
                out.writerow(['left_A', 'right_A', 'probability'])
                for i, v in enumerate(q.distances()):
                    out.writerow([i/10, (i+1)/10 if i < 179 else 'inf', v])
            print(f'Para-H2 model, E/kB = {e.mean_K:.5f} K, block SEM {e.sem_K:.5f} K')
            summary = dict(pairs=molecules, occupied_by=list(gas.state.occupant),
                           photons=gas.state.emitted, capture_s=gas.state.time_s,
                           thermal_exchange_eV=w.stats.heat, molecular_time_fs=w.stats.time,
                           cluster_K=e.mean_K, block_sem_K=e.sem_K, ground_mean_A=e.mean_distance,
                           parameters={k:v for k,v in vars(args).items() if k != 'folder'})
            (base / 'summary.json').write_text(json.dumps(summary, indent=2)+'\n', encoding='utf-8')
    return 0


if __name__ == '__main__':
    sys.exit(main())
