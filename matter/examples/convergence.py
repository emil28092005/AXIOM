"""Independent DMC runs. Requires only Python 3 and axiom-ground."""
import argparse
import concurrent.futures
import csv
import math
from pathlib import Path
import statistics
import subprocess
import tempfile


def series(name, population, step, blocks, replicas):
    for seed in range(1, replicas + 1):
        yield (name, population, step, blocks, 683 * seed + 41)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('engine', type=Path)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--jobs', type=int, default=3)
    args = parser.parse_args()
    args.folder.mkdir(parents=True, exist_ok=True)
    plans = [(2, 256, .0004, 36, 3)]
    for size in (3, 4):
        plans += [(size, 384, .0004, 100, 8), (size, 768, .0004, 100, 6),
                  (size, 512, .0002, 200, 8)]
    plans += [(size, 1280, .0001, 410, 4) for size in (3, 4)]
    tasks = [t for plan in plans for t in series(*plan)]

    def run(params):
        size, population, step, blocks, seed = params
        with tempfile.TemporaryDirectory() as work:
            subprocess.run([str(args.engine.resolve()), str(size), work, '--verify',
                            '--population', str(population), '--tau', str(step),
                            '--seed', str(seed), '--blocks', str(blocks)],
                           check=True, stdout=subprocess.DEVNULL)
            with open(Path(work, 'blocks.csv'), encoding='ascii') as f:
                last = list(csv.DictReader(f))[-1]
        print('DMC', params, last['mean_K'], flush=True)
        return last

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        with (args.folder / 'replicas.csv').open('w', newline='') as f:
            writer = None
            results = []
            for row in pool.map(run, tasks):
                if not writer:
                    writer = csv.DictWriter(f, fieldnames=row)
                    writer.writeheader()
                writer.writerow(row)
                f.flush()
                results.append(row)
    i = 0
    with (args.folder / 'convergence.csv').open('w', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['molecules','population','tau_invK','blocks','replicas',
                         'mean_K','replica_sem_K','mean_distance_A','reference_K'])
        for size, population, step, blocks, replicas in plans:
            group = results[i:i+replicas]
            energy = [float(r['mean_K']) for r in group]
            sem = statistics.stdev(energy) / math.sqrt(replicas)
            distance = statistics.mean(float(r['mean_distance_A']) for r in group)
            ref = {2:-3.8456, 3:-13.22, 4:-27.59}[size]
            writer.writerow([size, population, step, blocks, replicas,
                             statistics.mean(energy), sem, distance, ref])
            i += replicas


if __name__ == '__main__':
    main()
