"""Check independent NPT streams and compare molar volume with a measured fit.

Reference: S. N. Ishmaev et al., Sov. Phys. JETP 57, 228 (1983), p in kbar.
https://jetp.ras.ru/cgi-bin/dn/e_057_01_0228.pdf
The fit describes the low-temperature HCP solid. The simulated cell is
cubic. The fit is used only here for comparison, never in the sampler.
"""
import argparse
import csv
import math
from pathlib import Path
import statistics

ATM = .101325
V0 = 23.00


def pressure(v):
    ratio = V0/v
    b = ratio**(2/3)-1
    return 100*ratio**(5/3)*b*(2.786+6.331*b)


def volume(p):
    low, high = 8., V0
    if p == 0:
        return V0
    if not 0 < p <= 2400:
        raise ValueError('Pressure outside the reference range')
    for _ in range(64):
        v = (low+high)/2
        if pressure(v)>p:
            low = v
        else:
            high = v
    return (low+high)/2


def measurements(directory):
    def records(name):
        with (directory/name).open() as fp:
            return [{k:float(v) for k,v in row.items()} for row in csv.DictReader(fp)]
    rows = records('isotherm.csv')
    replicas = records('volume-replicas.csv')
    keys = [(r['pressure_target_MPa'], int(r['beads'])) for r in rows]
    if len(set(keys))!=len(keys):
        raise ValueError('Duplicate conditions')
    results = {}
    for key,summary in zip(keys, rows):
        p,b = key
        runs = [r for r in replicas if (r['pressure_target_MPa'],r['beads'])==key]
        if len(runs)!=summary['runs'] or len(runs)<2 or len(set(r['seed'] for r in runs))!=len(runs):
            raise ValueError('Missing or duplicated pressure runs')
        for field in ('molar_cm3','bulk_modulus_MPa','energy_K','q6','bragg','limited'):
            values = [r[field] for r in runs]
            for expr,value in [(field,statistics.mean(values)),('sem_'+field,statistics.stdev(values)/math.sqrt(len(runs)))]:
                if not math.isclose(value,summary[expr],rel_tol=1.e-10,abs_tol=1.e-12):
                    raise ValueError(f'Inconsistent {expr}: {key}')
        v = summary['molar_cm3']
        ref = volume(p)
        if not math.isclose(pressure(ref),p,abs_tol=1.e-8):
            raise ValueError('Failed to invert equation of state')
        density = 2*1000*1.00782503223/v
        k = summary['bulk_modulus_MPa']
        results[key] = dict(pressure_MPa=p, beads=b, runs=len(runs), molar_cm3=v,
                            sem_cm3=summary['sem_molar_cm3'], fit_cm3=ref, percent=100*(v/ref-1),
                            density_kg_m3=density, bulk_MPa=k, sem_bulk_MPa=summary['sem_bulk_modulus_MPa'],
                            speed_m_s=math.sqrt(k*1e6/density), limited=summary['limited'],
                            points=[r['molar_cm3'] for r in runs])
    if len(replicas)!=sum(v['runs'] for v in results.values()):
        raise ValueError('Unreferenced replicas')
    return results


def draw(path, rows):
    import cairo
    surf=cairo.ImageSurface(cairo.FORMAT_ARGB32,2360,1432)
    c=cairo.Context(surf)
    c.scale(2,2)
    ink='edf6ff'
    gray='a2b7ce'
    line='293c50'
    teal='61eed3'
    gold='ffc177'
    blue='83adff'
    bg='091421'

    def color(h,opacity=1.):
        c.set_source_rgba(*(int(h[i:i+2],16)/255 for i in (0,2,4)),opacity)

    def text(x,y,label,px=15,h=ink,bold=0,align=0):
        c.select_font_face('Noto Sans',0,bold)
        c.set_font_size(px)
        color(h)
        c.move_to(x-align*c.text_extents(label).x_advance,y)
        c.show_text(label)

    def rule(x,y,u,v,h=line,width=1,opacity=1.):
        color(h,opacity)
        c.set_line_width(width)
        c.move_to(x,y)
        c.line_to(u,v)
        c.stroke()

    def dot(x,y,r,h,opacity=1.):
        color(h,opacity)
        c.arc(x,y,r,0,2*math.pi)
        c.fill()

    def fmt(x,d):
        return f'{x:.{d}f}'.replace('.',',')

    def marker(x,y,err):
        rule(x,y-err,x,y+err,teal,2.4)
        for t in (y-err,y+err):
            rule(x-5,t,x+5,t,teal,2.)
        dot(x,y,3.8,teal)

    color(bg)
    c.paint()
    text(40,38,'AXIOM    /    ПАРАВОДОРОД',14,teal,1)
    text(1140,38,'4,2 K    ·    32 молекулы    ·    6 запусков в каждой точке',15,gray,0,1)
    text(40,84,'Как меняется объём при сжатии',32,ink,1)
    rule(40,108,1140,108)
    rule(735,139,735,623)
    text(40,148,'Молярный объём, см³/моль',18,ink,1)
    text(772,148,'Уточнение при 1 атм',18,ink,1)
    text(772,177,'Объём, см³/моль',15,gray)
    for start,label,col in [(43,'PIMC   ·   256 срезов',teal),(294,'Уравнение из эксперимента',gold)]:
        rule(start,173,start+28,173,col,2.5)
        if col==teal:
            dot(start+14,173,4.5,teal)
        text(start+37,178,label,14,gray)
    def x(p): return 85+p*11.7
    def y(v): return 467-(v-19)*60
    def z(v): return 470-(v-22.42)*406
    for v in range(19,24):
        rule(84,y(v),690,y(v))
        text(69,y(v)+5,str(v),14,gray,0,1)
    for p in range(0,51,10):
        rule(x(p),211,x(p),467,line,1,.54)
        text(x(p),492,str(p),14,gray,0,.5)
    text(386,519,'Внешнее давление, МПа',15,gray,0,.5)
    color(gold)
    c.new_path()
    c.set_line_width(2.4)
    for i in range(501):
        c.line_to(x(i/10),y(volume(i/10)))
    c.stroke()
    pts=[rows[p,256] for p in (0,10,30,50)]
    for r in pts:
        xx=x(r['pressure_MPa'])
        yy=y(r['molar_cm3'])
        dot(xx,yy,7,bg)
        dot(xx,yy,5,teal)
        text(xx+6,yy+27,fmt(r['molar_cm3'],3),15,teal,1,.5)
    text(40,558,'Отклонение от уравнения',15,ink,1)
    for i,r in enumerate(pts):
        xp=50+166*i
        text(xp,587,str(int(r['pressure_MPa']))+' МПа',14,gray)
        text(xp,616,fmt(r['percent'],2).replace('-','−')+' %',21,teal,1)
    for v in [22.5,22.6,22.7,22.8,22.9,23.0]:
        rule(820,z(v),1137,z(v))
        text(810,z(v)+5,fmt(v,1),14,gray,0,1)
    rule(820,z(volume(ATM)),1137,z(volume(ATM)),gold,2)
    text(1137,z(volume(ATM))-10,fmt(volume(ATM),3)+'   ·   по уравнению',14,gold,0,1)
    for i,b in enumerate((64,128,256)):
        r=rows[ATM,b]
        xp=873+i*102
        for j,v in enumerate(r['points']):
            dot(xp-30+j*7,z(v),3.7,blue,.83)
        marker(xp+22,z(r['molar_cm3']),r['sem_cm3']*406)
        text(xp,492,str(b),15,ink,1,.5)
        text(xp,521,fmt(r['molar_cm3'],3),16,teal,1,.5)
        text(xp,544,'± '+fmt(r['sem_cm3'],3),14,teal,0,.5)
    text(976,573,'Число срезов пути',15,gray,0,.5)
    dot(781,608,4,blue)
    text(794,613,'Один запуск',14,gray)
    marker(927,608,5)
    text(941,613,'Среднее ± 1 SEM',14,gray)
    rule(40,643,1140,643)
    text(40,671,'Модель в кубической ячейке. Кривая получена по измерениям гексагонального кристалла у Ишмаева и соавт. (1983).',15,gray)
    text(40,696,'Ошибка среднего учитывает разброс запусков. Влияние размера ячейки, шага и потенциала в неё не входит.',15,gray)
    surf.write_to_png(str(path))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('table',type=Path)
    parser.add_argument('--png',type=Path,help='Optional figure. Needs Pycairo and Noto Sans.')
    args = parser.parse_args()
    rows = measurements(args.directory)
    with args.table.open('w',newline='') as fp:
        names = [name for name in next(iter(rows.values())) if name!='points']
        log=csv.DictWriter(fp,names,extrasaction='ignore',lineterminator='\n')
        log.writeheader()
        for key in sorted(rows):
            r=rows[key]
            log.writerow(r)
            print(f"{r['pressure_MPa']:8g} MPa   {r['beads']:3d}   {r['molar_cm3']:.5f} +/- "
                  f"{r['sem_cm3']:.5f}   fit {r['fit_cm3']:.5f}   {r['percent']:+.3f}%")
    if args.png:
        if not rows or any(r['runs']!=6 for r in rows.values()):
            parser.error('This figure is laid out for the six-stream study.')
        draw(args.png,rows)


if __name__ == '__main__':
    main()
