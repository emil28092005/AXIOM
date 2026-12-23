"""Собрать 96 молекул из 192 пар свободных зарядов и продолжить расчёт."""
from argparse import ArgumentParser
from contextlib import ExitStack
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import random
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
GROUPS = {
    'A': (978398447, 1429693946, 2462500923),
    'B': (3783324328, 4113386308, 1160628010),
    'C': (861268195, 4220682257, 2248803815),
    'D': (2334867332, 1835274844, 487145338),
}


def arguments():
    p = ArgumentParser(description=__doc__, allow_abbrev=False)
    p.add_argument('out', type=Path, help='Новый каталог')
    choice = p.add_mutually_exclusive_group()
    choice.add_argument('--group', choices=list(GROUPS), default='A',
                        help='Повторить исходные заряды группы A, B, C или D')
    choice.add_argument('--origin-seed', type=int, help='Новый набор из 24 камер')
    p.add_argument('--direct',action='store_true',help='Читать захват по фотонам, пропустить сборки по 32 H₂')
    p.add_argument('--jobs', type=int, choices=range(1, 9), default=4)
    p.add_argument('--seed', type=int, default=31)
    p.add_argument('--qseed', type=int, default=1024182)
    p.add_argument('--field', type=float, default=0.)
    p.add_argument('--glide', type=int, choices=range(65), metavar='0..64', default=48)
    p.add_argument('--density', type=float, default=.041)
    p.add_argument('--bath', type=float, default=48.)
    end = p.add_mutually_exclusive_group()
    end.add_argument('--setup', action='store_true', help='Остановиться после получения молекул')
    end.add_argument('--classical', action='store_true', help='Остановиться после этапа при 9 К')
    end.add_argument('--quick', action='store_true', help='Остановиться после пробы с нагревом')
    a = p.parse_args()
    if a.out.exists():
        p.error('Нужен новый каталог. Для продолжения есть --pack96 DIR --resume')
    if not (.03 <= a.density <= .045 and 15 <= a.bath <= 80 and 0 <= a.field <= 96):
        p.error('Область модели 0.030–0.045 Å⁻³, 15–80 К, поле 0–96 К')
    for s in (a.origin_seed, a.seed, a.qseed):
        if s is not None and not 0 < s < 2**53:
            p.error('Зерно должно быть целым числом от 1 до 2⁵³−1')
    return a


def assemble(dest, seed, jobs, direct=False):
    # Both routes transfer the coordinates and velocities of the 24 AXMs.
    # Direct transfer checks charge IDs using the emission journal alone.
    from prepare import feed, gas_seeds
    from crystal import load_feed
    from join import joined
    src = dest / 'origin'
    print(f'64p + 64e   ·   {seed}', flush=True)
    rows = feed(src / 'feed', jobs, plan=gas_seeds(seed))
    if direct:
        (src / 'source.txt').write_text(f'{seed}\n')
        return
    with ExitStack() as stack:
        cells, gas = load_feed(src / 'feed', stack, [r[3] for r in rows])
        with joined(cells, gas, src, .0315, 16, seed) as q:
            q.save(src / 'joined.axq')
    (src / 'source.txt').write_text(f'{seed}\n')


def run():
    a = arguments()
    examples = ROOT / 'matter' / 'examples'
    sys.path.insert(0, str(examples if examples.is_dir() else ROOT / 'examples'))
    tool = os.environ.get('AXIOM_LAYERS', str(ROOT / 'bin' / 'axiom-layers'))
    seeds = GROUPS[a.group]
    if a.origin_seed is not None:
        seeds = random.Random(a.origin_seed).sample(range(1, 2**32), 3)
    with TemporaryDirectory(prefix='axiom-96-') as name:
        inputs = [Path(name) / str(seed) for seed in seeds]
        for folder, seed in zip(inputs, seeds):
            assemble(folder, seed, a.jobs, a.direct)
        subprocess.run([tool, '--pack96', a.out, '--setup', '--seed', str(a.seed),
                        '--qseed', str(a.qseed), '--field', str(a.field),
                        '--glide', str(a.glide), '--bath', str(a.bath),
                        '--density', str(a.density), '--cells', *inputs], check=True)
    print('192p + 192e → 192 H + 192 γ → 96 H₂', flush=True)
    if a.setup:
        return
    stop = ['--classical'] if a.classical else ['--quick'] if a.quick else []
    # The same process remains stoppable from the interface at every stage.
    os.execv(tool, [tool, '--pack96', str(a.out), '--resume', *stop])


if __name__ == '__main__':
    try:
        run()
    except (ValueError, RuntimeError, OSError, subprocess.CalledProcessError) as err:
        sys.exit(f'AXIOM   {err}')
