"""Plot measured centroids, local environments and diffraction of two driven samples.

Run from the full project or SDK with Python 3 and Pycairo.
"""
from argparse import ArgumentParser
import cmath
import json
import math
from pathlib import Path
import statistics

from inspect96 import centroids, check, compare, intensity, load, records, stack
from verify96 import ROOT


def read_branch(angle):
    path = ROOT/f'shift-{angle}'
    box, planes, _, _, _ = load(path/'4K.axp')
    centres = centroids(planes)
    lines = [r for r in records(path/'detector.csv') if r['h']=='4' and r['k']=='2']
    check([int(r['l']) for r in lines]==list(range(-6,7)), 'detector indices')
    for r in lines:
        idx = 4,2,int(r['l'])
        compare(r['centroid_intensity'], intensity(box,centres,idx), 'centroid peak')
        compare(r['mean_slice_intensity'], statistics.fmean(intensity(box,p,idx) for p in planes), 'slice peak')
    summary = json.loads((path/'summary.json').read_text())
    dr = records(path/'drive.csv')
    check(len(dr)==241 and int(dr[-1]['angle_deg'])==angle, 'force journal')
    code = stack(box,centres)
    check(code==summary['states'][-1]['sequence']==dr[-1]['sequence'], 'layer code')
    a,b,c = box
    phase = cmath.phase(sum(cmath.exp(6j*math.tau*z/c) for _,_,z in centres))/math.tau
    pts = []
    for x,y,z in centres:
        layer = 6*z/c-phase
        i = round(layer)%6
        pts.append((math.remainder(x,a),math.remainder(y,b),(i+math.remainder(layer,1)-2.5)*c/6,i))
    return pts,code,lines,summary,dr


def draw(out):
    import cairo
    w,h=1560,1110
    surf=cairo.ImageSurface(cairo.FORMAT_ARGB32, w*2,h*2)
    g=cairo.Context(surf)
    g.scale(2,2)
    ink,dim,sub,bg,rule='f1f5ff','a8bdd7','88a3c4','0a1321','2c4056'
    teal,gold,blue='57e6cc','ffbd69','80abff'
    palette={'A':teal,'B':gold,'C':blue}

    def rgb(h):
        return tuple(v/255 for v in bytes.fromhex(h))

    def setcol(c,alpha=1.):
        g.set_source_rgba(*rgb(c),alpha)

    def label(x,y,s,px=18,col=ink,bold=0,align=0,limit=0):
        g.select_font_face('Noto Sans',0,bold)
        g.set_font_size(px)
        a=g.text_extents(s).x_advance
        check(not limit or a<limit, 'label too long '+s)
        check(x-a*align>=12 and x+a*(1-align)<=w-12, 'label outside plot')
        g.move_to(x-a*align,y)
        setcol(col)
        g.show_text(s)

    def line(x,y,x2,y2,c=rule,width=1,opacity=1.):
        setcol(c,opacity)
        g.set_line_width(width)
        g.move_to(x,y)
        g.line_to(x2,y2)
        g.stroke()

    def box(x,y,dx,dy,c,alpha=1.):
        setcol(c,alpha)
        g.rectangle(x,y,dx,dy)
        g.fill()

    def circle(x,y,r,c):
        g.new_path()
        g.arc(x,y,r,0,math.tau)
        setcol(c)
        g.fill()

    def atom(x,y,r,h,depth):
        u,v=x-r*.29,y-r*.35
        grad=cairo.RadialGradient(u,v,0,u,v,1.58*r)
        for t,f in [(0,.90),(.15,.43),(.4,0.),(.85,-.68),(1.,-.33)]:
            parts=[(a+(1-a)*f if f>=0 else a*(1+f))*(.92+.018*depth) for a in rgb(h)]
            grad.add_color_stop_rgb(t,*parts)
        g.set_source(grad)
        g.new_path()
        g.arc(x,y,r,0,math.tau)
        g.fill_preserve()
        g.set_line_width(.9)
        setcol(h,.88)
        g.stroke()

    def fmt(number,n=2):
        return f'{float(number):.{n}f}'.replace('.',',')

    setcol(bg)
    g.paint()
    label(52,47,'AXIOM    /    ПАРАВОДОРОД',17,teal,1)
    label(w-52,47,'96 H₂     ·     6 СЛОЁВ     ·     1 АТМ',17,dim,1,1)
    label(50,101,'Один образец, два направления сдвига',41,ink,1)
    label(52,140,'Начальные координаты и скорости совпадают. Во втором слое 16 молекул. Жёсткость пружины 0,40 эВ/Å².',21,dim)
    line(52,165,w-52,165)
    line(w/2,189,w/2,1004)
    for k,(angle,name,color) in enumerate([(90,'Гексагональная',teal),(150,'Кубическая',gold)]):
        pts,seq,lines,stats,drive=read_branch(angle)
        left=52+k*765
        right=left+690
        label(left,221,str(angle)+'°',37,color,1)
        label(left+105,221,name,29,ink,1)
        label(right,220,'  '.join(seq),24,dim,1,1)
        label(left,260,'Центроиды при 4,2 К   ·   схема по слоям',18,dim,1)
        label(right,260,fmt(stats['density_kg_m3'])+' кг/м³',20,ink,1,1)
        sine,cosine=math.sin(.31),math.cos(.31)
        for i in range(6):
            y=300+i*42
            c=palette[seq[i]]
            line(left+37,y,right,y,rule,1,.6)
            label(left+9,y+7,seq[i],20,c,1,.5)
        for x,y,z,i in sorted(pts,key=lambda p:p[1]*cosine-p[0]*sine):
            depth=y*cosine-x*sine
            atom(left+370+(x*cosine+y*sine)*33,405+z*13.4+depth*1.75,11.8,palette[seq[i]],depth)

        label(left,572,'Окружение молекул во время сдвига',19,ink,1)
        for j,(s,c) in enumerate([('ГПУ',teal),('ГЦК',gold)]):
            xx=right-147+j*84
            circle(xx,565,4.7,c)
            label(xx+13,572,s,17,c,1)
        x0=left+53
        span=right-x0-18
        box(x0,601,span*1100/2400,93,blue,.085)
        for n in (0,48,96):
            y=694-n*93/96
            line(x0,y,x0+span,y)
            label(x0-13,y+6,str(n),16,sub,0,1)
        for j,(col,c) in enumerate([('hcp',teal),('fcc',gold)]):
            for idx,d in enumerate(drive):
                x=x0+span*int(d['time_fs'])/2400
                y=694-int(d[col])*93/96
                (g.move_to if idx==0 else g.line_to)(x,y)
            g.set_line_width(2.6)
            setcol(c)
            g.stroke()
            circle(x,y,4.4,c)
        for i in range(5):
            label(x0+span*i/4,722,str(i*600),16,dim,0,.5)
        label(left,755,'Время, фс     ·     пружина действует до 1 100 фс',16,dim)
        label(right,755,'Работа  '+fmt(drive[-1]['work_eV'],4)+' эВ',17,ink,1,1)

        label(left,811,'Дифракция при 4,2 К',20,ink,1)
        label(right,811,'(4, 2, l)    ·    256 срезов',18,dim,0,1)
        for n in (0,.25,.5):
            y=959-n*224
            line(x0-12,y,x0+span+12,y)
            label(x0-19,y+6,fmt(n) if n else '0',16,sub,0,1)
        for i,d in enumerate(lines):
            val=float(d['mean_slice_intensity'])
            x=x0+span*i/12
            size=val*224
            box(x-12,959-size,24,size,color if val>.3 else sub)
            if val>.3:
                label(x,959-size-10,fmt(val,3),15,color,1,.5)
            label(x,987,str(i-6).replace('-','−'),16,dim,0,.5)
    line(52,1012,w-52,1012)
    label(52,1048,'Снизу показана средняя нормированная интенсивность по квантовым срезам, рассчитанная на Rattle.',18,dim)
    label(52,1080,'Два выбранных опыта с зерном 42. При других начальных скоростях результат может измениться.',18,dim)
    surf.write_to_png(str(out))


if __name__=='__main__':
    p=ArgumentParser(description=__doc__)
    p.add_argument('out',type=Path)
    opt=p.parse_args()
    if opt.out.exists():
        p.error('Choose a new PNG file')
    draw(opt.out)
