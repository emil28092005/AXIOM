"""Prepare eight separate H2 cells for the bulk equilibrium calculation.

Retain both parent protons, the electron capture bookkeeping, every emitted
photon, and one independently loadable AXM per cell. No duplication of a cell.
"""
import csv
from pathlib import Path
import sys
import random
import argparse
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from axiom import Plasma, Recording


def gas_seeds(root):
    rng=random.Random(root ^ 0x4158494f4d)
    return [(rng.getrandbits(52),rng.getrandbits(52)) for _ in range(8)]


def prepare(index, out, record_to=None, plan=None, journal=None):
    gas_seed,seed=plan[index] if plan is not None else (31+index,index or 1753)
    gas = Plasma(seed=gas_seed)
    photons = []
    offset = 8*index
    while gas.state.atoms < gas.state.total:
        t = gas.event()
        if journal:
            journal.capture(gas,t)
        photons.append((index, gas_seed, gas.state.time_s, offset+t.proton, offset+t.electron,
                        t.photon_eV, t.wavelength_nm))
    with gas.confine(seed=seed) as w:
        if w.pairs():
            raise ValueError(f'Cell {index} did not start as atomic hydrogen')
        record = Recording('От атомов H к молекулам') if record_to is not None and index == 0 else None
        if record is not None:
            record.append(w)
        if journal:
            journal.atoms(w)
        # If a cell is slow, keep its coordinates, velocities, electronic
        # solution and stream. Only the coupling to the bath is changed.
        def pairs():
            return [(p.first, p.second) for p in w.pairs()]

        def mark():
            nonlocal stride,ticks
            ticks+=1
            if journal and ticks%10==0:
                journal.atoms(w)
            if record and ticks%stride==0:
                if len(record)>=1199:
                    record.decimate()
                    stride*=2
                if ticks%stride==0:
                    record.append(w)

        stride,ticks=1,0
        events=[]
        for attempt in range(1,17 if plan is not None else 2):
            w.bath(300,7)
            if record is None:
                w.step(15500)
            else:
                for _ in range(620):
                    w.step(25)
                    mark()
            group=pairs()
            events.append((index,attempt,'bath',w.stats.time,len(group),w.stats.heat))
            if len(group)!=4:
                continue
            w.bath(300,0)
            ref=w.stats.balance
            drift=0.
            for step in range(1,5251):
                w.step()
                if record is not None and step%25==0:
                    mark()
                if pairs()!=group:
                    events.append((index,attempt,'break',w.stats.time,len(pairs()),w.stats.heat))
                    break
                drift=max(drift,abs(w.stats.balance-ref))
            else:
                events.append((index,attempt,'stable',w.stats.time,len(group),w.stats.heat))
                break
        else:
            raise ValueError(f'No four stable pairs in cell {index} after intervals {attempt}')
        if record is not None and ticks%stride:
            record.append(w)
        if journal and ticks%10:
            journal.atoms(w)
        if plan is not None:
            print(f'Cell {index}   4 H2 stable   {w.stats.time:.2f} fs   {attempt} intervals',flush=True)
        w.save(out / f'{index}.axm')
        if record is not None:
            record.save(record_to, view=dict(mode=1, chart=2, numbers=True))
        molecules = [(index, seed, 4*index+i+1, offset+a, offset+b,
                      offset+gas.state.occupant[a-1], offset+gas.state.occupant[b-1])
                     for i, (a, b) in enumerate(group)]
        status = (index, seed, gas_seed, gas.state.time_s, gas.state.radiated_eV, w.stats.time,
                  w.stats.heat, drift)
        return status, photons, molecules, gas, events


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--jobs', type=int, default=1)
    args = parser.parse_args()
    feed(args.out, args.jobs)


def feed(folder, jobs, record_to=None, plan=None, journal=None):
    folder.mkdir(exist_ok=True, parents=True)
    with ThreadPoolExecutor(max_workers=jobs) as executor:
        rows = list(executor.map(lambda i: prepare(i, folder, record_to, plan, journal if i==0 else None), range(8)))
    def table(name, header, data):
        with (folder / (name+'.csv')).open('w', newline='') as stream:
            writer = csv.writer(stream, lineterminator='\n')
            writer.writerow(header.split())
            writer.writerows(data)
    table('cells', 'cell seed gas_seed gas_s photons_eV MD_fs heat_eV max_isolated_drift_eV',
          (row[0] for row in rows))
    table('emission', 'cell gas_seed time_s proton electron photon_eV nm',
          (photon for row in rows for photon in row[1]))
    table('lineage', 'cell seed molecule proton_a proton_b captured_electron_a captured_electron_b',
          (mol for row in rows for mol in row[2]))
    if plan is not None:
        table('pairing','cell interval phase time_fs pairs heat_eV',
              (event for row in rows for event in row[4]))
    print('64p + 64e -> 64H + 64 photons -> 32 H2')
    print(f'{sum(row[0][4] for row in rows):.6f} eV in photons, '
          f'{sum(row[0][6] for row in rows):.6f} eV into MD from baths', flush=True)
    return rows


if __name__ == '__main__':
    main()
