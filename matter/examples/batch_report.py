"""Plot measured search lengths, Bragg peaks and NPT data for the 12 trials."""
import argparse
import csv
import math
import json
import statistics
from pathlib import Path
from batch import report, HEAD, COLUMNS


def read(path):
    with path.open() as fp:
        return list(csv.DictReader(fp))


def load(root,joined=False):
    plan=read(root/'plan.csv')
    trials=read(root/'outcomes.csv')
    if len(plan)!=12 or len(trials)!=len(plan):
        raise ValueError('This figure is for the twelve completed trials')
    for setup,row in zip(plan,trials):
        data=report(root,*(int(setup[k]) for k in HEAD),joined=joined)
        if dict(zip(COLUMNS,map(str,data)))!=row or row['verified']!='1':
            raise ValueError('Expected the verified AXIOM 1.0 sample set')
        source=root/row['seed']
        attempts=json.loads((source/'attempts.json').read_text())
        row['time']=sum(a['stop'] for a in attempts[:-1])+int(row['first_hit'])
        row['snapshots']={p['sample']:float(p['rattle_I']) for p in read(source/'material/peaks.csv') if p['hkl']=='111'}
    return trials


def comparison(data,experiment,style):
    surface,c,ink,gray,line,teal,gold,blue,bg,color,text,rule,dot,fmt=style
    color(bg)
    c.paint()
    text(40,38,'AXIOM    /    ПЕРЕНОС КООРДИНАТ',14,teal,1)
    text(1140,38,'12 парных опытов    ·    32 молекулы параводорода',15,gray,0,1)
    text(40,86,'Что меняется при переносе тех же молекул',32,ink,1)
    text(40,120,'В каждой строке одни и те же восемь ячеек. Оба способа дали упорядоченный образец во всех двенадцати случаях.',16,gray)
    for x,label,col in [(40,'Случайные положения в кубе',blue),(391,'Сохранены центры масс и скорости, затем выполнено сжатие',teal)]:
        dot(x+6,157,5,col)
        text(x+21,162,label,15,col,1)
    rule(40,184,1140,184)
    text(39,218,'Опыт',16,ink,1)
    text(147,218,'До сигнала, тыс. проходов',17,ink,1)
    text(558,218,'Плотность, кг/м³',17,ink,1)
    text(889,218,'Модуль сжатия, МПа',17,ink,1)
    axes=[(147,497,[0,8,16,24,32,40,48],'time',.001,0),
          (558,826,[87.6,87.8,88,88.2,88.4,88.6],'rho',1.,1),
          (889,1123,[150,170,190,210,230],'bulk_MPa',1.,0)]
    for x,y,ticks,field,scale,digits in axes:
        convert=lambda v:x+(y-x)*(v-ticks[0])/(ticks[-1]-ticks[0])
        for v in ticks:
            k=convert(v)
            text(k,250,fmt(v,digits),13,gray,0,.5)
            rule(k,262,k,609)
        for i,(a,b) in enumerate(zip(data,experiment)):
            cy=274+i*29.4
            if field=='time':
                text(40,cy+4,a['trial'].zfill(2),14,ink,1)
                text(66,cy+4,b['branch_K']+' K',13,teal)
            xa,xb=convert(float(a[field])*scale),convert(float(b[field])*scale)
            rule(x,cy,y,cy,line,1,.65)
            rule(xa,cy-3,xb,cy+3,gray,1.3)
            dot(xa,cy-3,4.35,blue)
            dot(xb,cy+3,4.35,teal)
        rule(x-23,638,y+13,638)
        avg=statistics.median if field=='time' else statistics.mean
        text(x,667,'Медиана' if field=='time' else 'Среднее',14,gray)
        for j,(items,col) in enumerate(((data,blue),(experiment,teal))):
            value=avg(float(t[field])*scale for t in items)
            text(x+j*118,699,fmt(value,1 if field=='bulk_MPa' else 2),23,col,1)
    text(40,664,'Ветка',14,gray)
    text(40,689,'с переносом',14,teal)
    rule(40,722,1140,722)
    text(40,757,'Сигнал дважды проверен при 21 K. Плотность и модуль объёмного сжатия измерены при 4,2 K и одной атмосфере.',15,ink)
    text(40,789,'Проходы показывают длину поиска по веткам. Они не измеряют физическое время кристаллизации.',15,gray)
    text(40,820,'Малая периодическая ячейка. Модуль чувствителен к флуктуациям объёма за короткую выдержку.',15,gray)


def draw(root,path,paired=None):
    import cairo
    data=load(root)
    width,height=1180,855
    surface=cairo.ImageSurface(cairo.FORMAT_ARGB32,2*width,2*height)
    c=cairo.Context(surface)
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

    def fmt(x,d=3):
        return f'{float(x):.{d}f}'.replace('.',',')

    if paired:
        experiment=load(paired,True)
        for a,b in zip(data,experiment):
            if a['seed']!=b['seed']:
                raise ValueError('Different seed ordering')
            for item in (root/a['seed']/'origin/feed').iterdir():
                if item.read_bytes()!=(paired/b['seed']/'origin/feed'/item.name).read_bytes():
                    raise ValueError(f'Cells differ in the two runs at {item}')
        comparison(data,experiment,(surface,c,ink,gray,line,teal,gold,blue,bg,color,text,rule,dot,fmt))
        surface.write_to_png(str(path))
        return

    def average(key):
        return statistics.mean(float(t[key]) for t in data)

    color(bg)
    c.paint()
    text(40,38,'AXIOM    /    САМОСБОРКА',14,teal,1)
    text(1140,38,'В каждом опыте    ·    64 протона и 64 электрона образуют 32 H₂',15,gray,0,1)
    text(40,85,'Во всех 12 опытах возник кристаллический порядок',31,ink,1)
    text(40,118,'После короткого охлаждения понадобилась выдержка. В 11 опытах хватило одного раунда, в последнем — двух.',16,gray)
    rule(40,143,1140,143)
    text(40,177,'Когда появился сигнал',19,ink,1)
    text(655,177,'Пик {111}',19,ink,1)
    text(934,177,'При 4,2 K и 1 атм',19,ink,1)
    colors={29:blue,33:teal,37:gold}
    for i,t in enumerate(colors):
        x=345+86*i
        dot(x,172,4.4,colors[t])
        text(x+12,177,f'{t} K',15,colors[t],1)
    text(40,211,'№',14,gray)
    text(77,211,'Зерно',14,gray)
    axis=lambda n:187+414*n/48000
    for n in range(0,49,6):
        x=axis(n*1000)
        text(x,211,str(n),14,gray,0,.5)
        rule(x,224,x,605,gray if n==24 else line,1,.6 if n==24 else 1)
    for x,label,col in [(690,'21 K',teal),(772,'4,2 K',gold),(854,'60 K',blue),(984,'кг/м³',gray),(1092,'МПа',gray)]:
        text(x,211,label,14,col,1,.5)
    rule(627,159,627,606)
    rule(913,159,913,606)
    for i,r in enumerate(data):
        y=239+i*32
        text(40,y+5,f'{i+1:02}',14,gray)
        text(77,y+5,r['seed'],14,ink)
        x=axis(r['time'])
        col=colors[int(r['branch_K'])]
        rule(axis(0),y,axis(48000),y,line,1)
        if r['rounds']=='2':
            rule(axis(0),y,axis(24000),y,gray,2)
            rule(axis(24000),y-6,axis(24000),y+6,gray,2)
        rule(axis(0 if r['rounds']=='1' else 24000),y,x,y,col,2.4)
        dot(x,y,5,col)
        text(x+11,y+5,fmt(r['time']/1000,1),13,col,1)
        for j,(k,col) in enumerate(zip(('crystal','expanded','heated'),(teal,gold,blue))):
            x=690+82*j
            text(x,y+5,fmt(r['snapshots'][k]),15,col,0,.5)
        text(984,y+5,fmt(r['rho'],2),15,ink,0,.5)
        text(1092,y+5,fmt(r['bulk_MPa'],1),15,ink,0,.5)
    text(393,632,'Проходы до первого сигнала, тыс.',14,gray,0,.5)
    text(772,632,'Конечные состояния',14,gray,0,.5)
    text(984,632,'Плотность',14,gray,0,.5)
    text(1092,632,'Модуль B',14,gray,0,.5)
    rule(40,656,1140,656)
    for x,number,unit,label in [
        (40,fmt(average('rho'),2),'кг/м³','Средняя плотность'),
        (394,fmt(average('volume'),3),'см³/моль','Средний молярный объём'),
        (778,fmt(max(float(t['echo_error_mm']) for t in data),4),'мм','Наибольшая ошибка в «Эхо»')]:
        text(x,702,number+'  '+unit,23,teal,1)
        text(x,730,label,15,gray)
    text(40,775,'Маркер показывает первую выдержку, после которой порядок дважды подтвердился при 21 K. Проходы не равны секундам.',15,ink)
    text(40,801,'Нагрев до 60 K проведён на отдельной копии. Для оценки модуля сжатия B взяты 1000 проходов при 4,2 K.',15,gray)
    text(40,827,'Малая периодическая ячейка параводорода. Двенадцать разных начальных условий и один алгоритм поиска.',15,gray)
    surface.write_to_png(str(path))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('png',type=Path)
    parser.add_argument('--paired',type=Path,help='Second set with positions from the joined molecular clouds')
    args=parser.parse_args()
    draw(args.folder,args.png,args.paired)
