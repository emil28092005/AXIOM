"""Рассчитать отклик двух копий образца на заданные изменения скорости."""
from argparse import ArgumentParser
import csv
import json
from math import dist, sqrt, fsum
from pathlib import Path
import sys
import tempfile
from response96 import World, N, source_file


def stats(frame, marker):
    a,b = frame.arm
    dr = [dist(p,q) for p,q in zip(a.position,b.position)]
    return dr[marker],max(dr),sqrt(fsum(x*x for x in dr)/N),sum(x>=.05 for x in dr)


def relative_stats(frame, marker):
    """Align the two unwrapped centres of mass without rotating either copy."""
    a,b=frame.arm
    vectors=[tuple(y-x for x,y in zip(p,q)) for p,q in zip(a.position,b.position)]
    drift=[fsum(column)/N for column in zip(*vectors)]
    dr=[dist(v,drift) for v in vectors]
    return (*drift,dr[marker],max(dr),sqrt(fsum(d*d for d in dr)/N),sum(d>=.05 for d in dr))


def ancestry(info):
    if not info.traced:
        raise ValueError('Для экспорта GLB нужна исходная таблица parents.csv')
    return [dict(molecule=i+1,source=1+i//32,cell=1+i//4,seed=str(info.chamber_seed[i//4]),
                 protons=info.proton[2*i:2*i+2],electrons=info.electron[2*i:2*i+2])
            for i in range(N)]


def events(world):
    for k in range(world.info().impulses):
        event = world.event(k)
        yield dict(fs=event.time_fs,molecule=event.molecule,delta_m_s=list(event.delta_m_s),work_eV=event.work_eV)


def movie(source, control):
    with World(source,threads=1) as w:
        info = w.info()
        tags = ancestry(info)
        if not info.elapsed_fs:
            raise ValueError('Для анимации нужен хотя бы один шаг')
        positions, work, peak, rms = [], [], [], []
        pulses = list(events(w))
        labels = {p['molecule'] for p in pulses}
        for tag in tags:
            tag['targeted'] = tag['molecule'] in labels
        for t in range(info.elapsed_fs+1):
            f = w.read(t)
            work.append(f.work_eV)
            _, maximum, mean, _ = stats(f,0)
            peak.append(maximum)
            rms.append(mean)
            positions.append([tuple(p) for p in f.arm[0 if control else 1].position])
        meta = dict(temperature_K=info.initial_temperature_K,slices=info.beads,
                    box_A=list(info.box),branch='control' if control else 'stimulated',
                    representation='RPMD_centroids',substeps=info.substeps,
                    interaction='Silvera-Goldman',velocity_seed=str(info.seed),
                    events=pulses,pair_work_eV=work,pair_max_A=peak,pair_rms_A=rms,
                    source_crc32=info.input_crc32)
    return list(range(len(positions))),positions,tags,meta


def save(world,out,target,xyz):
    info=world.info()
    pulses=list(events(world))
    target = target or (pulses[0]['molecule'] if pulses else 1)
    if not 1<=target<=N:
        raise ValueError('Молекула с номером 1..96')
    facts=dict(beads=info.beads,seed=info.seed,substeps=info.substeps,box_A=list(info.box),
               initial_temperature_K=info.initial_temperature_K,source_crc32=info.input_crc32,
               tracer=target,elapsed_fs=info.elapsed_fs,events=pulses)
    if info.traced:
        facts['parents']=ancestry(info)
    world.save(out/'response.axj')
    with (out/'response.csv').open('x') as stream:
        writer=csv.writer(stream,lineterminator='\n')
        writer.writerow(['fs','impulses','work_eV','tracer_A','maximum_A','rms_A','over_0.05A']+
                        [s+'_'+k+'_eV' for s in ('control','stimulated')
                         for k in ('kinetic_RP','spring','potential','residual')]+
                        ['com_x_A','com_y_A','com_z_A','aligned_tracer_A','aligned_maximum_A',
                         'aligned_rms_A','aligned_over_0.05A'])
        drift=[0.,0.]
        for j in range(1+info.elapsed_fs):
            f=world.read(j)
            readings=stats(f,target-1)
            row=[j,f.impulses,f.work_eV,*readings]
            for k,arm in enumerate(f.arm):
                row.extend([arm.kinetic_eV,arm.spring_eV,arm.potential_eV,arm.residual_eV])
                drift[k]=max(drift[k],abs(arm.residual_eV))
            aligned=relative_stats(f,target-1)
            writer.writerow([*row,*aligned])
    facts.update(work_eV=f.work_eV,max_abs_residual_eV=drift,final_tracer_A=readings[0],
                 final_maximum_A=readings[1],final_rms_A=readings[2],final_com_A=list(aligned[:3]),
                 final_aligned_tracer_A=aligned[3],final_aligned_rms_A=aligned[5])
    (out/'info.json').write_text(json.dumps(facts,allow_nan=False,indent=2)+'\n')
    if xyz:
        a,b,c=info.box
        for k,name in enumerate(('control','stimulated')):
            with (out/(name+'.xyz')).open('x') as stream:
                for j in range(1+info.elapsed_fs):
                    arm=world.read(j).arm[k]
                    print(N,file=stream)
                    print(f'Lattice="{a} 0 0 0 {b} 0 0 0 {c}" Properties=species:S:1:pos:R:3:vel:R:3:id:I:1',
                          f'pbc="T T T" time_fs={j} model=RPMD branch={name}',file=stream)
                    for i,(p,v) in enumerate(zip(arm.position,arm.velocity)):
                        print('X',*p,*v,i+1,file=stream)
    return {k:v for k,v in facts.items() if k!='parents'}


def main():
    parser = ArgumentParser(description=__doc__,allow_abbrev=False)
    parser.add_argument('source',type=Path,help='Папка нагрева, last.axt, 4K.axp, hot.axp или запись .axj')
    parser.add_argument('out',type=Path,help='Новая папка для результатов')
    parser.add_argument('--fs',type=int,required=True,help='Конечный момент в фс, до 2048')
    parser.add_argument('--hit',nargs=5,action='append',default=[],metavar=('FS','ID','VX','VY','VZ'),
                        help='Момент в фс, молекула от 1 до 96 и добавка скорости в м/с, можно повторять')
    parser.add_argument('--target',type=int,help='Номер молекулы для измерения отклика')
    parser.add_argument('--xyz',action='store_true',help='Обе траектории центроидов в ExtXYZ')
    parser.add_argument('--seed',type=int,help='Начальное число для скоростей, по умолчанию 42')
    parser.add_argument('--substeps',type=int,choices=[1,2,4,8],help='Шагов на фс, по умолчанию 2')
    parser.add_argument('--threads',type=int,default=4,help='От 1 до 16 вычислительных потоков')
    args=parser.parse_args()
    file=source_file(args.source)
    if file.suffix.lower()=='.axj' and (args.seed is not None or args.substeps is not None):
        parser.error('Для продолжения используются параметры из AXJ')
    if args.out.exists():
        parser.error('Укажите новую папку')
    if args.target is not None and not 1<=args.target<=N:
        parser.error('Молекула от 1 до 96')
    seed=42 if args.seed is None else args.seed
    with World(file,seed,args.substeps or 2,args.threads) as w:
        t=w.info().elapsed_fs
        hits=[(int(f),int(i),tuple(map(float,d))) for f,i,*d in args.hit]
        if not t<=args.fs<=2048 or any(not t<=f<=args.fs for f,_,_ in hits):
            parser.error('Проверьте границы времени')
        for f,i,d in sorted(hits,key=lambda item:item[0]):
            if f>t:
                w.advance(f-t)
            w.kick(i,d)
            t=f
        if args.fs>t:
            w.advance(args.fs-t)
        args.out.parent.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=args.out.parent) as tmp:
            out=Path(tmp)/'data'
            out.mkdir()
            result=save(w,out,args.target,args.xyz)
            out.rename(args.out)
        print(json.dumps(result,allow_nan=False,indent=2))


if __name__=='__main__':
    try:
        main()
    except (OSError,ValueError,TypeError) as err:
        sys.exit(f'AXIOM   {err}')
