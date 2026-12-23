"""Сборка, движение и отклик 96 молекул без границ. Все времена в фс."""
from argparse import Action,ArgumentParser
import csv
import json
from pathlib import Path
import sys
import tempfile
from vacuum96 import World,Plan,N,PERIOD


def parents(info):
    return [dict(molecule=i+1,source=1+i//32,cell=1+i//4,seed=str(info.chamber_seed[i//4]),
                 protons=info.proton[2*i:2*i+2],electrons=info.electron[2*i:2*i+2]) for i in range(N)]


def events(w):
    for i in range(w.info.hits):
        h=w.hit(i)
        yield dict(fs=h.time_fs,molecule=h.molecule,delta_m_s=list(h.delta_m_s),work_K=h.work_K)


def parameters(w):
    info=w.info
    cfg=info.plan
    return dict(model='Silvera-Goldman / translating fixed-width packets',sigma_A=cfg.sigma_A,
                release_fs=cfg.release_fs,tau_fs=[cfg.first_tau_fs,cfg.second_tau_fs],
                substeps=cfg.substeps,first_500_fs_substeps=2*cfg.substeps,
                record_every_fs=PERIOD,elapsed_fs=info.elapsed_fs,events=list(events(w)))


def movie(source):
    with World(source) as w:
        info=parameters(w)
        if not info['elapsed_fs']:
            raise ValueError('Нужно не менее 20 фс для анимации')
        tags=parents(w.info)
        labels={h['molecule'] for h in info['events']}
        for row in tags:
            row['targeted']=row['molecule'] in labels
        times,positions,energy,groups=[],[],[],[]
        for f in w.frames():
            times.append(f.time_fs)
            positions.append([tuple(x) for x in f.position])
            energy.append(f.energy/N)
            groups.append(f.largest)
        info.update(energy_per_molecule_K=energy,largest_group=groups,neighbor_A=5.5,
                    representation='free_packet_centres',colors='targeted')
        return times,positions,tags,info


def save(w,folder,xyz=False):
    w.save(folder/'vacuum.axu')
    summary=parameters(w)
    summary.update(parents=parents(w.info))
    with (folder/'vacuum.csv').open('x') as out:
        writer=csv.writer(out,lineterminator='\n')
        writer.writerow(['fs','hits','largest','groups','edges','outer','Rg_A','E_K','K_K','Z_K',
                         'V_K','heat_K','work_K','residual_K','cx','cy','cz','vx','vy','vz'])
        maxerr=0.
        for f in w.frames():
            writer.writerow([f.time_fs,f.hits,f.largest,f.groups,f.edges,f.outer,f.radius_A,
                             f.energy/N,f.kinetic_K/N,f.localization_K/N,f.potential_K/N,
                             f.heat_K/N,f.work_K/N,f.residual_K/N,*f.center,*f.drift])
            maxerr=max(maxerr,abs(f.residual_K/N))
    summary.update(energy_per_molecule_K=f.energy/N,max_abs_residual_per_molecule_K=maxerr,
                   largest_group=f.largest,groups=f.groups,neighbor_A=5.5,radius_A=f.radius_A)
    (folder/'vacuum.json').write_text(json.dumps(summary,indent=2,allow_nan=False)+'\n')
    if xyz:
        with (folder/'vacuum.xyz').open('x') as out:
            for f in w.frames():
                print(N,file=out)
                print('Properties=species:S:1:pos:R:3:vel:R:3:id:I:1 pbc="F F F"',
                      f'time_fs={f.time_fs} model=AXIOM_packet',file=out)
                for i,(p,v) in enumerate(zip(f.position,f.velocity),1):
                    print('X',*p,*v,i,file=out)
    return {k:v for k,v in summary.items() if k!='parents'}


class Impulse(Action):
    def __call__(self,parser,namespace,values,option_string=None):
        sequence=getattr(namespace,'impulses',[])
        if option_string=='--edge':
            sequence.append((int(values[0]),None,float(values[1])))
        else:
            sequence.append((int(values[0]),int(values[1]),tuple(map(float,values[2:]))))
        namespace.impulses=sequence


def main():
    parser=ArgumentParser(description=__doc__,allow_abbrev=False)
    parser.add_argument('source',type=Path,help='Папка с 24 камерами или файл .axu')
    parser.add_argument('out',type=Path,help='Новое имя папки для записи')
    parser.add_argument('--fs',type=int,default=30000,help='Конечный момент до 200000 фс, по умолчанию 30000')
    parser.add_argument('--trim',type=int,help='Начать ветвь до толчков в этом кадре')
    parser.add_argument('--release',type=int,help='Отключить теплоотвод в указанный момент, 0 для газа')
    parser.add_argument('--sigma',type=float,help='Ширина пакета по одной оси в Å, 0,25…0,48')
    parser.add_argument('--tau',type=float,nargs=2,metavar=('T1','T2'),help='Два времени затухания в фс')
    parser.add_argument('--substeps',type=int,choices=(1,2,4,8))
    parser.add_argument('--hit',nargs=5,action=Impulse,metavar=('FS','ID','VX','VY','VZ'),
                        help='Толчок по H₂ 1…96. Добавка скорости в м/с, можно повторять')
    parser.add_argument('--edge',nargs=2,action=Impulse,metavar=('FS','SPEED'),help='Толчок наружу по крайней H₂')
    parser.add_argument('--xyz',action='store_true',help='Дополнительно сохранить все кадры в ExtXYZ')
    parser.add_argument('--verify',action='store_true',help='Повторить всё движение побитно до сохранения')
    a=parser.parse_args()
    if a.out.exists():
        parser.error('Укажите новую папку')
    resume=a.source.suffix.lower()=='.axu' or (a.source/'vacuum.axu').is_file()
    if resume and any(v is not None for v in (a.sigma,a.tau,a.release,a.substeps)):
        parser.error('У сохранения уже есть параметры. Для их изменения укажите исходные камеры')
    if a.trim is not None and not resume:
        parser.error('Для перемотки укажите файл .axu')
    plan=None if resume else Plan(.4 if a.sigma is None else a.sigma,*(a.tau or (20.,800.)),
                                  10000 if a.release is None else a.release,a.substeps or 2)
    with World(a.source,plan) as w:
        if a.trim is not None:
            w.trim(a.trim)
        hits=getattr(a,'impulses',[])
        current=w.info.elapsed_fs
        if not current<=a.fs<=200000 or a.fs%PERIOD or any(
                not current<=t<=a.fs or t%PERIOD for t,i,d in hits):
            parser.error('Все времена кратны 20 фс и лежат в интервале расчёта')
        for t,i,d in sorted(hits,key=lambda x:x[0]):
            if t>current:
                w.advance(t-current)
            if i is None:
                f=w.frame()
                i=f.outer
                d=f.radial(i,d)
            w.kick(i,d)
            current=t
        if a.fs>current:
            w.advance(a.fs-current)
        if a.verify:
            w.replay()
        a.out.parent.mkdir(exist_ok=True,parents=True)
        with tempfile.TemporaryDirectory(dir=a.out.parent,prefix='.flight-') as name:
            folder=Path(name)
            facts=save(w,folder,a.xyz)
            folder.rename(a.out)
        print(json.dumps(facts,allow_nan=False,indent=2))


if __name__=='__main__':
    try:
        main()
    except (OSError,ValueError,TypeError,OverflowError,ZeroDivisionError) as err:
        sys.exit(f'AXIOM    {err}')
