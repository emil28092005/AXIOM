"""Перенести расчёт AXIOM в 3D-сцену glTF 2.0 с метками частиц."""
from argparse import ArgumentParser
import csv
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from geometry96 import BinaryScene, to_scene
from inspect96 import N, STEPS, STAGES, centroids, check, classifications, load, registry, thermal_paths, isobaric_paths

ROOT = Path(__file__).resolve().parents[1]
# Colours are in linear RGB. They distinguish environments or identities,
# never predicted optical properties.
HCP = ('HCP', (.027, .68, .55))
FCC = ('FCC', (1., .42, .062))
OTHER = ('Other', (.15, .29, .59))
PALETTE = (HCP, FCC, OTHER, ('Lilac', (.61, .22, .76)))
FOCUS = ('Active', (1., .45, .053))
BACKGROUND = ('Environment', (.085, .39, .52))


def parents(root):
    path = root/'parents.csv'
    check(path.stat().st_size <= 20000, 'Слишком большой файл происхождения молекул')
    with path.open(newline='') as f:
        rows = list(csv.DictReader(f))
    check(len(rows) == N, 'Ожидалось 96 молекул')
    out = []
    for i, row in enumerate(rows):
        j = i//4
        item = dict(molecule=int(row['id']), cell=int(row['cell']), seed=row['seed'],
                    source=int(row['source']),
                    protons=[int(row['proton_'+k]) for k in 'ab'],
                    electrons=[int(row['electron_'+k]) for k in 'ab'])
        check((item['molecule'], item['cell'], item['source']) == (i+1, j+1, i//32+1)
              and 0 < int(item['seed']) < 2**64, 'Неверный индекс камеры')
        check(all((p-1)//8 == j for key in ('protons','electrons') for p in item[key]),
              'Заряд из другой камеры')
        out.append(item)
    for key in ('protons', 'electrons'):
        check(sorted(p for m in out for p in m[key]) == list(range(1, 193)), 'Нарушена нумерация частиц')
    check(all(m['seed'] == out[4*(i//4)]['seed'] for i,m in enumerate(out))
          and len(set(m['seed'] for m in out)) == 24, 'Метки исходных камер повреждены')
    return out


def fold(r, box):
    return tuple(math.remainder(x, length) for x, length in zip(r, box))


def state(args, ids):
    extra = {}
    if args.stage in ('NVT','NPT'):
        loader,filename = (isobaric_paths,'isobar.axn') if args.stage=='NPT' else (thermal_paths,'last.axt')
        box, paths, extra = loader(args.source if args.source.is_file() else args.source/filename)
        name, temperature = extra['ensemble'], extra['temperature_K']
    else:
        box, paths, name, temperature, steps = load(args.source/(args.stage+'.axp'))
        check(name == args.stage and steps == STEPS[STAGES.index(name)], 'Незавершённый снимок')
    check(0 <= args.slice <= len(paths), 'Такого среза нет')
    points = paths[args.slice-1] if args.slice else centroids(paths)
    kinds = classifications(box, points)
    for tags, k in zip(ids, kinds):
        tags['environment'] = k
    colors = [dict(hcp=HCP, fcc=FCC, other=OTHER)[k] for k in kinds]
    info = dict(stage=name, temperature_K=temperature, slices=len(paths), box_A=box,
                representation='slice' if args.slice else 'centroids', slice=args.slice,
                metric='local_adaptive_CNA')
    if extra:
        info.update(extra)
        if not args.slice:
            info['sequence'] = registry(box, points)
    # Only a final sample has a measured pressure series. Store its mean
    # separately from lengths of the instantaneous simulation box.
    report = args.source/'summary.json'
    if name == '4K' and report.is_file() and report.stat().st_size <= 20000:
        data = json.loads(report.read_bytes())
        check(data['molecules'] == N and data['slices'] == len(paths)
              and data['temperature_K'] == temperature, 'Отчёт другой серии')
        for key in ('density_kg_m3','bulk_MPa','pressure_MPa','molar_cm3'):
            check(0 < float(data[key]) < 10000, 'Единицы отчёта')
            info[key] = float(data[key])
        row = data['states'][-1]
        if not args.slice:
            check(row['stage'] == name and row['fcc'] == kinds.count('fcc')
                  and row['hcp'] == kinds.count('hcp'), 'Отчёт о другой структуре')
            info['sequence'] = str(row['sequence'])
    return [0.], [[fold(r, box) for r in points]], colors, info


def unfold(frames, lengths):
    # Pick a continuous periodic image in fractional coordinates. Multiplying
    # by the *current* box preserves affine compression across each crossing.
    previous = None
    for points, box in zip(frames, lengths):
        current = []
        for i, point in enumerate(points):
            raw = tuple(x/length for x, length in zip(point, box))
            anchor = previous[i] if previous is not None else (0., 0., 0.)
            v = tuple(a + math.remainder(b-a, 1.) for a, b in zip(anchor, raw))
            current.append(v)
            points[i] = tuple(u*length for u, length in zip(v, box))
        previous = current


def compression(args, ids):
    frames, lengths, times, temperatures = [], [], [], []
    for chunk in range(14):
        path = args.source/'frames'/f'00-{chunk:04}.xyz'
        check(path.stat().st_size < 200000, 'Большой кадр сжатия')
        with path.open() as f:
            while line := f.readline():
                check(int(line) == N, 'Размер камеры')
                header = f.readline()
                match = re.fullmatch(r'Lattice="([^"]+)" .* step=(\d+) stage=motion .* slices=1\s*', header)
                check(match, 'Заголовок траектории')
                matrix = tuple(map(float, match[1].split()))
                box = matrix[::4]
                check(len(matrix) == 9 and all(8 <= x < 64 for x in box), 'Размеры камеры')
                check(int(match[2]) == len(times)*50, 'Неполная траектория сжатия')
                times.append(int(match[2]))
                temperatures.append(float(header.split(' T=')[1].split()[0]))
                lengths.append(box)
                row = []
                for i in range(N):
                    data = f.readline().split()
                    check(len(data) == 8 and data[0] == 'X' and int(data[-1]) == i+1, 'Номер молекулы')
                    row.append(tuple(map(float, data[1:4])))
                frames.append(row)
    check(times == list(range(0, 6501, 50)), 'Нужно 131 состояние сжатия')
    unfold(frames, lengths)
    return times, frames, [PALETTE[m['source']-1] for m in ids], dict(
        box_by_frame_A=lengths, colors='source_batch', temperature_by_frame_K=temperatures,
        representation='classical_centres')


def pulse(args, ids):
    if (ROOT/'python').is_dir():
        sys.path.insert(0, str(ROOT/'python'))
    from slip import Drive
    check((args.source/'drive.axd').is_file() or args.track, 'Нужна запись сдвига drive.axd')
    frames, times, impulses = [], [], []
    ordered, temperatures, work = [], [], []
    with Drive(args.source, 42 if args.track else 0) as world:
        if args.track:
            world.restore(args.track)
        info = world.origin
        box = tuple(info.box)
        for i, tags in enumerate(ids):
            tags['layer'] = int(info.layer[i])
            check(tags['protons'] == list(info.proton[2*i:2*i+2]) and
                  tags['electrons'] == list(info.electron[2*i:2*i+2]), 'Несовместимая траектория')
        for idx in range(len(world)):
            frame = world[idx]
            check(frame.time_fs == idx*10, 'Разрыв времени')
            frames.append([tuple(x) for x in frame.position])
            times.append(frame.time_fs)
            ordered.append([frame.hcp, frame.fcc, frame.pattern])
            temperatures.append(frame.temperature_K)
            work.append(frame.work_eV)
            if frame.elapsed_fs == 10:
                impulses.append(dict(start_fs=frame.time_fs-10, layer=frame.layer,
                                     angle_deg=frame.angle_deg, strength=frame.strength))
    check(len(frames) >= 2 and impulses, 'Сначала сделайте сдвиг')
    unfold(frames, [box]*len(times))
    layers = {row['layer'] for row in impulses}
    colors = [FOCUS if tags['layer'] in layers else BACKGROUND for tags in ids]
    return times, frames, colors, dict(box_A=box, impulses=impulses, colors='ever_driven',
                                       temperature_by_frame_K=temperatures, order_by_frame=ordered,
                                       work_by_frame_eV=work, representation='classical_centres')


def atoms(args, ids):
    check(1 <= args.molecule <= 96, 'Номер молекулы от 1 до 96')
    tracer = os.environ.get('AXIOM_LAYERS', str(ROOT/'bin'/'axiom-layers'))
    frames, times, tags = [], [], []
    selected = ids[args.molecule-1]
    with tempfile.TemporaryDirectory(prefix='axiom-3d-') as name:
        target = Path(name)/'camera'
        subprocess.run([tracer, '--origin96', args.source, str(args.molecule), target],
                       check=True, timeout=150, stdout=subprocess.DEVNULL)
        with (target/'atoms.xyz').open() as f:
            while line := f.readline():
                check(int(line) == 8, 'Число атомов камеры')
                fs = float(f.readline().split('time_fs=')[-1])
                row = []
                for i in range(8):
                    item = f.readline().split()
                    p, e, m = map(int, item[-3:])
                    tag = dict(proton=p, electron=e, molecule=m, cell=selected['cell'])
                    if not frames:
                        check((p, e) in zip(ids[m-1]['protons'], ids[m-1]['electrons'])
                              and ids[m-1]['cell'] == selected['cell'], 'Атом оказался в другой камере')
                        tags.append(tag)
                    check(tags[i] == tag, 'Изменился номер атома')
                    row.append(tuple(map(float, item[1:4])))
                frames.append(row)
                times.append(fs)
        with (target/'motion.csv').open(newline='') as f:
            data = list(csv.DictReader(f))
            temperatures = [float(item['temperature_K']) for item in data]
            pairs = [int(item['pairs']) for item in data]
            linked = [int(item[f'bound{args.molecule}']) for item in data]
    check(len(frames) >= 2 and len(data) == len(frames), 'Пустая запись камеры')
    ids[:] = tags
    palette = [FOCUS if t['molecule'] == args.molecule else BACKGROUND for t in tags]
    return times, frames, palette, dict(cell=selected['cell'], highlighted=args.molecule,
                                       temperature_by_frame_K=temperatures, pairs_by_frame=pairs,
                                       bound_by_frame=linked, representation='hydrogen_nuclei',
                                       colors='final_pair')


def response(args, ids):
    sys.path.insert(0,str(ROOT/'thermal/response'))
    from pulse96 import movie
    times, frames, tags, info = movie(args.source,args.control)
    ids[:] = tags
    colors = [FOCUS if t['targeted'] else BACKGROUND for t in tags]
    return times, frames, colors, info


def vacuum(args, ids):
    sys.path.insert(0,str(ROOT/'thermal/free'))
    if args.source.suffix.lower() == '.axy' or (args.source/'motion.axy').is_file():
        from openmotion import movie
        times, frames, tags, info = movie(args.source, args.packet)
    else:
        check(args.packet is None, 'Параметр --packet относится только к AXY')
        from flight import movie
        times, frames, tags, info = movie(args.source)
    ids[:] = tags
    colors = [FOCUS if t['targeted'] else BACKGROUND for t in tags]
    return times, frames, colors, info


def build(args):
    if (args.source.suffix.lower() in ('.axu','.axy') or
        (args.source/'vacuum.axu').is_file() or (args.source/'motion.axy').is_file()):
        check(args.mode in ('state','vacuum'), 'Для записи AXU или AXY используйте режим vacuum')
        args.mode = 'vacuum'
    elif args.mode == 'vacuum':
        raise ValueError('Нужен файл .axu, .axy или его папка')
    check(args.packet is None or args.mode=='vacuum','Параметр --packet относится только к AXY')
    if args.source.suffix.lower() == '.axj' or (args.source/'response.axj').is_file():
        check(args.mode in ('state','response'), 'Для записи AXJ используйте режим response')
        args.mode = 'response'
    elif args.mode == 'response':
        raise ValueError('Нужен файл .axj или его папка')
    check(not args.control or args.mode == 'response', 'Контроль доступен для записи отклика')
    if args.source.is_file() and args.source.suffix.lower() in ('.axt','.axn'):
        stage = 'NPT' if args.source.suffix.lower()=='.axn' else 'NVT'
        check(args.mode=='state' and args.stage in (None,stage), 'Неверный этап теплового образца')
        args.stage=stage
    folder = args.source.parent if args.source.is_file() else args.source
    ids = [] if args.mode in ('response','vacuum') else parents(folder)
    animated = args.mode != 'state'
    check(args.slice == 0 or not animated, 'Срез доступен для статичного состояния')
    check(args.track is None or args.mode == 'pulse', 'Запись AXD используется только для сдвига')
    check(args.rate is None or animated, 'Темп доступен для анимации')
    check(args.molecule is None or args.mode == 'atoms', 'Выбор молекулы доступен для камеры атомов')
    if args.molecule is None:
        args.molecule = 1
    check(args.stage is None or not animated, 'Этап доступен для статичного состояния')
    args.stage = args.stage or ('NPT' if (args.source/'isobar.axn').is_file() else 'NVT' if (args.source/'last.axt').is_file() else '4K')
    check(.001 <= args.scale <= 10., 'Масштаб от 0,001 до 10 метров сцены на ангстрем')
    check(args.rate is None or 1 <= args.rate <= 10000, 'Темп от 1 до 10000 фс/с')
    radius = .286 if args.mode == 'atoms' else 1.055
    name = 'H' if args.mode == 'atoms' else 'H2'
    label = dict(atoms='Binding', pulse='Shift', compression='Compression', response='Response', vacuum='Vacuum', state='Sample')[args.mode]
    compute = dict(atoms=atoms, pulse=pulse, compression=compression, response=response, vacuum=vacuum, state=state)[args.mode]
    times, frames, colors, info = compute(args, ids)
    check(len(times) == len(frames) and times[0] == 0 and
          all(math.isfinite(b) and a < b for a, b in zip(times, times[1:])), 'Метки времени')
    check(len(ids) == len(colors) and all(len(row) == len(ids) for row in frames),
          'Неполный набор частиц')
    info.update(mode=args.mode, metres_per_angstrom=args.scale, axes=['x','z','-y'],
                markers_radius_A=radius, particles=len(ids), frames=len(times), periodic=args.mode not in ('atoms','vacuum'))
    scene = BinaryScene(label, info, radius*args.scale)
    if animated:
        rate = args.rate or dict(atoms=30., pulse=300., compression=500., response=30., vacuum=300. if info.get("slices") else 600.)[args.mode]
        info.update(fs_per_second=rate, duration_fs=times[-1])
        scene.animation(label, [t/rate for t in times])
    for i, tags in enumerate(ids):
        mesh = scene.mesh(*colors[i])
        ident = tags['proton'] if name == 'H' else tags['molecule']
        coords = [to_scene(frame[i], args.scale) for frame in frames]
        scene.add(f'{name}_{ident:03}', mesh, coords, tags)
    return scene


def export(args):
    check(args.file.suffix.lower() == '.glb', 'Укажите файл с расширением .glb')
    check(not args.file.exists() or args.replace, 'Файл уже существует. Выберите другое имя')
    scene = build(args)
    data = scene.encode()
    # Publish only a complete file. Do not truncate existing paths on failure.
    fh = tempfile.NamedTemporaryFile(dir=args.file.parent, prefix='.axiom-', delete=False)
    try:
        with fh:
            fh.write(data)
        if args.replace:
            os.replace(fh.name, args.file)
        else:
            os.link(fh.name, args.file)
    finally:
        Path(fh.name).unlink(missing_ok=True)
    metadata = scene.root['extras']['axiom']
    print(f"{args.file.name}   {metadata['particles']} частиц   {metadata['frames']} кадр.   {len(data)} байт")


def arguments(argv=None):
    parser = ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('source', type=Path, help='Папка опыта на 96 молекул')
    parser.add_argument('file', type=Path, help='Выходная сцена .glb')
    parser.add_argument('--mode', choices=['state','compression','pulse','atoms','response','vacuum'], default='state',
                        help='Снимок, сжатие, сдвиг, движение восьми атомов, отклик RPMD или вакуум')
    parser.add_argument('--packet', type=Path, help='Исходный AXU для проверки номеров и экспорта AXY')
    parser.add_argument('--control', action='store_true', help='Экспорт контрольной траектории из AXJ')
    parser.add_argument('--stage', choices=STAGES[1:]+['NVT','NPT'], help='Стадия снимка. Автоматически NPT для Давления, NVT для Нагрева или 4K')
    parser.add_argument('--slice', type=int, default=0, help='0 для центроидов, 1…P для отдельного среза')
    parser.add_argument('--track', type=Path, help='Сохранение .axd вместо drive.axd из папки')
    parser.add_argument('--molecule', type=int, help='Номер H₂ для выбора камеры, по умолчанию 1')
    parser.add_argument('--rate', type=float, help='Фемтосекунд на секунду воспроизведения')
    parser.add_argument('--scale', type=float, default=.1, help='Метров сцены на ангстрем, по умолчанию 0.1')
    parser.add_argument('--replace', action='store_true', help='Заменить существующий GLB')
    return parser.parse_args(argv)


if __name__ == '__main__':
    try:
        export(arguments())
    except (ValueError, KeyError, TypeError, IndexError, OSError, subprocess.SubprocessError,
            OverflowError, csv.Error, ImportError) as err:
        sys.exit(f'AXIOM 3D    {err}')
