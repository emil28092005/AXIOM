extends RefCounted

const AREA=Rect2(142,207,1228,352)
const STATES=["12","23","free","pending"]
const SHORT=["Пара 1–2","Пара 2–3","Разлёт","Не определён"]
const COUNT=357
const HEIGHT=10
const MID=178
const ZOOM=[178,58,20]
var records={}
var i=7
var j=188
var selected=""
var second=""
var zoom=1
var highlight=true
var first_change=-1
var changed=0
var moments=[]

func load_grid(s,basis):
    if records.has(basis):return true
    var path=s.base.path_join("results/"+basis+"-sweep.csv")
    if not FileAccess.file_exists(path):return false
    var f=FileAccess.open(path,FileAccess.READ)
    if not f or f.get_length()>4000000:return false
    var header=f.get_csv_line()
    if header.size()!=15 or header[7]!="outcome":return false
    var grid=[]
    var counts=[0,0,0,0]
    var initial=-1.
    while not f.eof_reached():
        var row=f.get_csv_line()
        if row.size()<2:continue
        if row.size()!=15 or row[0]!=basis:return false
        if row[1]!="HHH" or row[4]!="0.005":continue
        var energy=row[2].to_float()
        var lag=row[3].to_float()
        if (grid.size()%COUNT==0 and energy<=initial) or (grid.size()%COUNT!=0 and (energy!=initial or grid[-1].lag>=lag)):return false
        initial=energy
        var state=STATES.find(row[7])
        var fs=row[5].to_int()
        if state<0 or (fs!=800 and fs!=2400):return false
        var val=null if row[8]=="" else row[8].to_float()
        grid.append({"energy":energy,"lag":lag,"fs":fs,"state":state,"internal":val,"dE":row[11].to_float()})
        counts[state]+=1
    if grid.size()!=COUNT*HEIGHT:return false
    records[basis]={"list":grid,"counts":counts}
    return true

func initialize(s,basis):
    if not load_grid(s,basis):return false
    selected=basis
    var other=s.BASIS[1-s.BASIS.find(basis)]
    second=other if load_grid(s,other) else ""
    first_change=-1
    changed=0
    if second!="":
        for k in COUNT*HEIGHT:
            if records[selected].list[k].state!=records[second].list[k].state:
                changed+=1
                if first_change<0:first_change=k
    return true

func advance(s,dx,dy):
    j=clampi(j+dx,MID-ZOOM[zoom],MID+ZOOM[zoom])
    i=clampi(i+dy,0,HEIGHT-1)
    s.queue_redraw()

func config():
    return records[selected].list[i*COUNT+j]

func at(x,y,b):
    return records[b].list[y*COUNT+x]

func point(s,p):
    var u=clampf((p.x-AREA.position.x)/AREA.size.x,0.,1.)
    var v=clampf((p.y-AREA.position.y)/AREA.size.y,0.,1.)
    j=MID-ZOOM[zoom]+mini(2*ZOOM[zoom],floori(u*(2*ZOOM[zoom]+1)))
    i=mini(HEIGHT-1,floori(v*HEIGHT))
    s.queue_redraw()

func center(s):
    j=188
    i=7
    zoom=1
    s.queue_redraw()

func action(s,key,k):
    match key:
        "span":
            zoom=k
            advance(s,0,0)
        "diff":highlight=not highlight
        "next":
            var current=i*COUNT+j
            for offset in range(1,COUNT*HEIGHT+1):
                var p=(current+offset)%(COUNT*HEIGHT)
                if records[selected].list[p].state!=records[second].list[p].state:
                    i=floori(p/float(COUNT))
                    j=p%COUNT
                    while absi(j-MID)>ZOOM[zoom]:zoom-=1
                    return
        "opposite":j=2*MID-j
        "case_row":i=k
        "control":open(s,true)

func open(s,control=false):
    var v=config()
    var data=s.launch(v.energy,v.lag,"HH" if control else "HHH",v.fs,selected)
    if data.is_empty():return false
    if not control and data.m.result.outcome!=STATES[v.state]:
        s.notify("Повторный расчёт дал иной исход. Проверьте таблицу и шаг интегрирования.")
        return false
    s.section=0
    var when=data.fs if data.m.result.confirmed_fs==null else data.m.result.confirmed_fs
    s.set_lab(data,when)
    s.notify("Траектория заново рассчитана по начальным условиям." if not control else "Контроль. Сохранена энергия первого атома, правый атом удалён.")
    return true

func describe(s,other,x,top):
    var v=at(j,i,other)
    var col=[s.ICE,s.SUN,s.PALE,s.ERROR][v.state]
    s.label(x,top,("cc-pVDZ" if other=="cc-pvdz" else "cc-pVTZ")+("    •" if selected==other else ""),16,s.DIM,true)
    s.label(x,top+38,SHORT[v.state],22,col,true)
    var line="E пары   "+s.fmt(v.internal,6)+" эВ" if v.internal!=null else "Шаг 0,005 фс"
    s.label(x,top+75,line,16,s.PALE,false,0.,248.)

func draw(s):
    s.box(Rect2(24,80,1392,559),s.PAPER,12,s.BORDER)
    s.label(48,121,"Карта столкновений",25,s.WHITE,true)
    s.label(354,120,"Два налетающих H, один H в центре",16,s.PALE)
    for k in 3:
        s.button(Rect2(752+k*120,96,110,35),["±80 фс","±20 фс","±1 фс"][k],"span."+str(k),"Масштаб по задержке. Шаг сетки меньше около нуля.",zoom==k,s.SEA,16)
    s.basis_row(1176,96)
    var colors=[s.ICE,s.SUN,Color("284562"),s.ERROR]
    var counts=records[selected].counts
    for k in 4:
        var x=[48,237,435,645][k]
        s.box(Rect2(x,157,17,17),colors[k],5)
        s.label(x+27,172,SHORT[k]+"   "+str(counts[k]),16,s.PALE)
    if second!="":
        s.button(Rect2(945,148,232,34),"Различий   "+str(changed)+" / 3570","diff","Включить белую отметку в ячейках, где смена электронного базиса меняет исход.",highlight,s.PALE,15)
        s.button(Rect2(1186,148,206,34),"Найти различие","next" if first_change>=0 else "","Перейти к следующей точке с разным исходом.",false,s.ICE,15)
    var left=MID-ZOOM[zoom]
    var cols=2*ZOOM[zoom]+1
    var dx=AREA.size.x/cols
    var dy=AREA.size.y/HEIGHT
    var x0=AREA.position.x
    var y0=AREA.position.y
    s.label(51,223,"эВ",14,s.DIM)
    for y in HEIGHT:
        var v=at(0,y,selected)
        var top=y0+y*dy
        s.label(123,top+22,s.fmt(v.energy,3 if v.energy==.125 else 2),16,s.WHITE if y==i else s.PALE,y==i,1.)
        s.area(Rect2(48,top,88,dy),"case_row."+str(y),"Изменить энергию на каждый входящий атом.")
        for k in cols:
            var u=at(left+k,y,selected)
            var rect=Rect2(roundf(x0+k*dx),roundf(top),roundf(x0+(k+1)*dx)-roundf(x0+k*dx),roundf(dy-3.))
            var color=colors[u.state]
            if y!=i:color=color.lerp(s.PAPER,.19)
            s.draw_rect(rect,color)
            if second!="" and highlight and u.state!=at(left+k,y,second).state:
                s.draw_rect(Rect2(rect.position,Vector2(rect.size.x,6)),s.WHITE)
    var box=Rect2(x0+(j-left)*dx,y0+i*dy,dx,dy-3)
    s.draw_rect(box.grow(2.),s.BASE,false,5.)
    s.draw_rect(box.grow(2.),s.WHITE,false,2.)
    s.area(AREA,"map","Потяни, чтобы выбрать исход. Счётчики относятся ко всей сетке. Плотность точек меняется по горизонтали.")
    var grid=[[-80.,-60.,-40.,-20.,-5.,0.,5.,20.,40.,60.,80.],
        [-20.,-15.,-10.,-5.,-1.,-.5,0.,.5,1.,5.,10.,15.,20.],
        [-1.,-.8,-.6,-.4,-.2,0.,.2,.4,.6,.8,1.]][zoom]
    for k in cols:
        var u=at(left+k,0,selected).lag
        var x=x0+(k+.5)*dx
        if u in grid:
            s.draw_line(Vector2(x,AREA.end.y),Vector2(x,AREA.end.y+7),s.DIM,1.)
            s.label(x,585,s.deg(u),14,s.PALE,false,.5)
        if absf(u)==1. and zoom!=2:
            s.draw_dashed_line(Vector2(x,y0-7),Vector2(x,AREA.end.y-3),Color(s.BASE,.8),1.25,4.)
    s.label(756,617,"Задержка справа, фс     ·     шаг 0,05 фс от −1 до +1     ·     за этими границами шаг 0,5 фс",15,s.DIM,false,.5)
    s.box(Rect2(24,654,1392,196),s.PAPER,12,s.BORDER)
    var q=config()
    s.label(48,691,"Входные условия",17,s.DIM,true)
    s.label(48,729,s.fmt(q.energy,3)+" эВ    ·    "+s.fmt(q.lag,2)+" фс",22,s.WHITE,true)
    s.label(48,766,"Длительность    "+str(q.fs)+" фс",16,s.PALE)
    describe(s,selected if second=="" else s.BASIS[0],406,691)
    if second!="":describe(s,s.BASIS[1],709,691)
    s.label(48,817,"Каждая ячейка — отдельный классический опыт. По числу ячеек нельзя судить о вероятности реакции в газе.",16,s.PALE,false,0.,967.)
    s.button(Rect2(1045,677,347,43),"Повторить столкновение     ↵","go","Рассчитать заново и сравнить исход со сводкой.",false,s.SEA,17,true)
    s.button(Rect2(1045,731,347,39),"Отразить начальные условия","opposite","Сменить знак задержки.",false,s.ICE,16)
    s.button(Rect2(1045,781,347,39),"Убрать третий атом","control","Повторить опыт с двумя ядрами. Энергия входящего атома остаётся прежней.",false,s.ICE,16)
