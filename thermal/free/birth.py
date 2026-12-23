"""От 192 пар зарядов до свободного образца из 96 H₂."""
from argparse import ArgumentParser
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
from flight import World,save
from vacuum96 import PROJECT


def main():
    parser=ArgumentParser(description=__doc__,allow_abbrev=False)
    parser.add_argument('out',type=Path,help='Новая папка для камер и результата')
    parser.add_argument('--origin-seed',type=int,help='Число для 24 камер. Если пропустить, оно случайное')
    parser.add_argument('--group',choices=('A','B','C','D'),help='Заряды из встроенной группы')
    parser.add_argument('--jobs',type=int,choices=range(1,9),default=3)
    parser.add_argument('--verify',action='store_true',help='Второй расчёт и проверка повторяемости')
    parser.add_argument('--xyz',action='store_true')
    parser.add_argument('--view',action='store_true',help='Открыть готовую запись в Vulkan')
    args=parser.parse_args()
    if args.out.exists():
        parser.error('Нужно новое имя. Уже собранные камеры открывает --vacuum96')
    if args.group and args.origin_seed is not None:
        parser.error('Выберите группу либо новое число')
    if args.group:
        source=['--group',args.group]
    else:
        seed=args.origin_seed if args.origin_seed is not None else 1+secrets.randbelow(2**53-1)
        source=['--origin-seed',str(seed)]
    print(*source,flush=True)
    subprocess.run([sys.executable,'-B',PROJECT/'layers/charges.py',args.out,'--setup','--direct',
                    '--jobs',str(args.jobs),*source],check=True)
    (args.out/'vacuum-source.txt').write_text(' '.join(source)+'\n')
    with World(args.out) as w:
        for i in range(30):
            w.advance(1000)
            x=w.frame()
            marker=args.out/'progress.tmp'
            marker.write_text(f'{i+1} {x.largest} {x.energy/96:.6f}\n')
            marker.replace(args.out/'vacuum-progress.txt')
            print(f'{i+1}/30 пс    {x.largest} H₂    {x.energy/96:.4f} K',flush=True)
        if args.verify:
            w.replay()
        facts=save(w,args.out,args.xyz)
        print(json.dumps(facts,allow_nan=False,indent=2),flush=True)
    if args.view:
        script=PROJECT/'thermal/open.sh'
        os.execv(script,[str(script),'--vacuum',str(args.out/'vacuum.axu')])


if __name__=='__main__':
    try:
        main()
    except (OSError,ValueError,subprocess.CalledProcessError) as err:
        sys.exit(f'AXIOM    {err}')
