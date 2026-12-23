"""Plot measured branches and pressure runs from sample/matter/continuation."""
import argparse
import csv
import json
import math
from pathlib import Path
import statistics
from hold import TEMPERATURES,scan

def records(path):
    with path.open() as fp:
        return list(csv.DictReader(fp))

def draw(root,path):
    import cairo
    hits=scan((root/'start.axq').read_bytes(),root,verify_only=True)
    branches=records(root/'holds.csv')
    initial=json.loads((root/'start.json').read_text())['bulk']
    if hits!=[33,37] or initial['seed']!=3700414549:
        raise ValueError('This layout is for the eight branches of seed 3700414549')
    width,height=1180,800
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

    def lineplot(rows,key,px,py,col,weight=1.5):
        c.new_path()
        color(col)
        c.set_line_width(weight)
        c.set_line_join(cairo.LINE_JOIN_ROUND)
        for row in rows:
            c.line_to(px(int(row['sweeps'])),py(float(row[key])))
        c.stroke()

    color(bg)
    c.paint()
    text(40,38,'AXIOM    /    ПАРАВОДОРОД',14,teal,1)
    text(1140,38,'32 молекулы    ·    16 срезов    ·    Зерно 3700414549',15,gray,0,1)
    text(40,85,'Как в одном образце возник кристаллический порядок',31,ink,1)
    text(40,117,'К концу 24-го цикла обе меры порядка были ниже порога. Из этого состояния запущено восемь опытов.',16,gray)
    rule(40,141,1140,141)
    text(40,178,'Выдержка при постоянном объёме',19,ink,1)
    text(660,178,'Переход в ветке 37 K',19,ink,1)
    for x,label,col in [(40,'Интенсивность {111}',teal),(260,'Порядок Q₆',gold)]:
        rule(x,202,x+28,202,col,2.4)
        text(x+36,207,label,14,gray)
    text(573,207,'До подтверждения',14,gray,0,1)
    rule(615,164,615,535)
    axis=lambda n:100+350*n/24000
    for n in (0,6000,12000,18000,24000):
        x=axis(n)
        rule(x,224,x,495)
        text(x,515,str(n//1000),14,gray,0,.5)
    for i,(r,t) in enumerate(zip(branches,TEMPERATURES)):
        selected=t in hits
        base=252+i*34
        rows=records(root/f'{t}K.csv')
        y=lambda v:base-42*v
        text(40,base-7,f'{t} K',15,ink if selected else gray,int(selected))
        rule(100,base,450,base)
        for k,col in [('Q',gold),('I',teal)]:
            lineplot(rows,k,axis,y,col,1.3)
        if selected:
            x=axis(int(r['sweeps']))
            dot(x,y(float(r['mean_bragg'])),3,teal)
        label=f"{int(r['sweeps']):,}".replace(',',' ') if selected else 'Нет за 24 тыс.'
        text(574,base-7,label,14,teal if selected else gray,int(selected),1)
    text(274,540,'Проходы с начала выдержки, тыс.',14,gray,0,.5)
    px=lambda n:705+(n-5600)*.171
    py=lambda v:465-v*320
    color(teal,.07)
    c.rectangle(px(7100),241,px(8100)-px(7100),224)
    c.fill()
    text((px(5600)+px(7100))/2,217,'37 K',15,ink,1,.5)
    text((px(7100)+px(8100))/2,217,'21 K',15,teal,1,.5)
    for v in (0,.2,.4,.6):
        rule(705,py(v),1133,py(v))
        text(690,py(v)+5,fmt(v,1),14,gray,0,1)
    for n in range(5600,8101,500):
        rule(px(n),241,px(n),465)
        text(px(n),490,str(n),14,gray,0,.5)
    c.set_dash([4,4])
    rule(705,py(.35),1133,py(.35),gray)
    c.set_dash([])
    text(715,py(.35)-8,'Порог 0,35',14,gray)
    rows=[r for r in records(root/'37K.csv') if int(r['sweeps'])>=5600]
    for k,col in [('Q',gold),('I',teal)]:
        lineplot(rows,k,px,py,col,2.6)
        for r in rows:
            if int(r['sweeps']) in (7100,7600,8100):
                dot(px(int(r['sweeps'])),py(float(r[k])),6,bg)
                dot(px(int(r['sweeps'])),py(float(r[k])),4.5,col)
    text(919,517,'Проходы Монте-Карло',14,gray,0,.5)
    text(919,540,'Точки отмечают первый сигнал и две проверки.',14,gray,0,.5)
    rule(40,563,1140,563)
    text(40,599,'После расширения',19,ink,1)
    text(40,628,'4,2 K    ·    1 атм    ·    256 срезов',15,gray)
    text(40,661,'Средние за последние 1000 проходов.',15,gray)
    text(40,685,'По одному расчёту на ветку.',15,gray)
    for x,label in [(624,'I{111}'),(811,'Q₆'),(987,'Объём, см³/моль'),(1140,'Плотность, кг/м³')]:
        text(x,599,label,14,gray,0,1)
    for i,(source,name) in enumerate([('start','Сразу'),('33K','Через 33 K'),('37K','Через 37 K')]):
        dest=root/('released-'+source)
        data=records(dest/'release.csv')[-100:]
        row=records(dest/'medium.axv')[0]
        v=float(row['molar_cm3'])
        y=630+i*31
        text(386,y,name,15,ink,1)
        for x,key,col in [(624,'bragg',teal),(811,'q6',gold)]:
            value=statistics.mean(float(r[key]) for r in data)
            start=x-138
            rule(start,y-5,start+88,y-5,line,8)
            rule(start,y-5,start+88*value/.7,y-5,col,8)
            text(x,y,fmt(value),15,col,1,1)
        text(987,y,fmt(v),15,ink,1,1)
        text(1140,y,fmt(2015.65006446/v,2),15,ink,1,1)
    rule(40,717,1140,717)
    text(40,748,'Каждая точка на кривых — среднее десяти отсчётов за 100 проходов. Проходы не измеряют физическое время.',15,gray)
    text(40,774,'Все ветки начинаются с одних координат и состояния генератора. Доля успешных веток не даёт вероятности кристаллизации.',15,gray)
    surface.write_to_png(str(path))

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('data',type=Path)
    parser.add_argument('png',type=Path)
    args=parser.parse_args()
    draw(args.data,args.png)
