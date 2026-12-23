extends RefCounted

const AREA=Rect2(102,692,1271,76)
const SPEED_TITLES=["250","500","1000","1500","2000"]
const DIRECTIONS=["+X","−X","+Y","−Y","+Z","−Z"]
var views=[Rect2(29,130,674,390),Rect2(737,130,674,390)]
var path=PackedVector2Array()
var average=PackedVector2Array()
var high=1.
var upto:=0

func invalidate():
    upto=0

func local_position(cell,x:Vector3,q:Vector3)->Vector3:
    return q+cell.fold(cell.world(x-cell.displayed_origin)-q,cell.L)

func overlay(ui,p,cell,rect:Rect2,arm:int):
    var cur=cell.centers[p.marker]
    var center=cell.project(cur)+rect.position
    var radius=maxf(13,1.27*cell.VIEW.y/cell.camera.size)
    if not rect.grow(-radius-2).has_point(center):
        return
    var tint=ui.TINTS[arm]
    if p.line and p.at>0:
        var pts=PackedVector2Array()
        var ref=cur
        for j in range(p.at,maxi(-1,p.at-181),-1):
            ref=local_position(cell,p.frames[j].r[arm][p.marker],ref)
            var pixel=cell.project(ref)+rect.position
            if not rect.grow(-3).has_point(pixel):break
            pts.push_back(pixel)
        if pts.size()>1:
            ui.draw_polyline(pts,ui.BASE,4.,true)
            ui.draw_polyline(pts,ui.WHITE,1.75,true)
            ui.draw_circle(pts[-1],3.75,tint)
        if arm==1:
            var other=cell.project(local_position(cell,p.frames[p.at].r[0][p.marker],cur))+rect.position
            if center.distance_to(other)>3. and rect.grow(-6).has_point(other):
                ui.draw_dashed_line(center,other,ui.SEA,1.8,4.)
                ui.draw_arc(other,5.,0,TAU,32,ui.SEA,1.7,true)
    ui.draw_arc(center,radius,0,TAU,56,ui.BASE,4.,true)
    ui.draw_arc(center,radius,0,TAU,56,tint,2.,true)
    var offset=Vector2(12.,-radius-30.)
    if center.y+offset.y<rect.position.y:
        offset.y=radius+4
    if center.x+offset.x+55.>rect.end.x:
        offset.x=-62
    var box=Rect2(center+offset,Vector2(54,24))
    ui.box(box,ui.BASE,8,tint)
    ui.label(box.get_center().x,box.position.y+17,"№ "+str(p.marker+1),14,ui.WHITE,true,.5)

func sign_text(ui,value:float,n:=2)->String:
    return ("+" if value>0. and absf(value)>=.5*pow(10.,-n) else "")+ui.fmt(value,n)

func axes(ui,cell,origin:Vector2):
    for k in 3:
        var axis=[Vector3.RIGHT,Vector3.UP,Vector3.BACK][k]
        var vec=(cell.project(cell.world(axis))-cell.project(Vector3.ZERO))*2.4
        if vec.length()<3.:continue
        var v=vec.normalized()
        var a=origin+vec
        var color=[ui.SUN,ui.SEA,ui.ICE][k]
        ui.draw_line(origin,a,color,1.8,true)
        ui.draw_colored_polygon(PackedVector2Array([a,a-6.*v+3.*v.orthogonal(),a-6.*v-3.*v.orthogonal()]),color)
        var at=a+14.*v
        ui.label(at.x,at.y+4,["X","Y","Z"][k],14,color,true,.5)
    ui.draw_circle(origin,3.,ui.WHITE)

func chamber(ui,p,k:int):
    var rect=views[k]
    var cell=ui.cells[k]
    var x=rect.position.x-5
    var left=x+19
    var right=x+665
    var f=p.frames[p.at]
    var tone=ui.TINTS[k]
    ui.box(Rect2(x,82,684,477),ui.PAPER,14,ui.BORDER)
    ui.draw_circle(Vector2(left+6,108),5.,tone)
    ui.label(left+24,116,"Контроль" if k==0 else "Воздействие",22,ui.WHITE,true)
    ui.draw_line(Vector2(left,134),Vector2(right,134),ui.BORDER,1.)
    if k==0:
        ui.label(right,115,"Старт   "+ui.deg(p.origin.temperature)+" K     ·     96 H₂     ·     "+str(p.origin.beads)+" срезов",16,ui.PALE,false,1.)
    else:
        ui.button(Rect2(right-432,92,157,33),"Без переноса   C","align","Совместить центры масс. Влияет на обе кривые, цвет и кадр справа. Данные и работа сохраняются.",p.aligned,ui.SEA,14)
        ui.button(Rect2(right-267,92,155,33),"Цвет по отклику","map","От синего к оранжевому с ростом смещения относительно контроля. Белый маркер показывает выбранную H₂.",p.colors,tone,14)
        ui.button(Rect2(right-104,92,104,33),"След","trail","Линия показывает до 180 фс пути выбранной молекулы. Бирюзовый кружок справа отмечает положение контроля.",p.line,ui.ICE,14)
    ui.cube(cell,rect.position)
    ui.draw_texture_rect(cell.get_texture(),rect,false)
    if not ui.track and ui.zoom<=1.12:
        var top=169
        var px=left
        if k==0:
            ui.label(px,top,"Время",14,ui.DIM)
            ui.label(px,top+32,"%d фс"%p.at,22,tone,true)
            ui.label(px,top+78,"Шаг",14,ui.DIM)
            ui.label(px,top+104,ui.fmt(1./p.origin.steps,[0,0,1,1,2,2,2,2,3][p.origin.steps])+" фс",17,ui.WHITE,true)
            axes(ui,cell,Vector2(px+56,437))
            ui.label(px,top+150,"Скорости",14,ui.DIM)
            ui.label(px,top+176,"№ "+str(int(p.origin.seed)),16,ui.PALE,false,0.,114.)
        else:
            ui.label(px,top,"Сдвиг № "+str(p.marker+1),14,ui.DIM)
            ui.label(px,top+32,ui.fmt(f.delta[p.marker],3)+" Å",22,tone,true)
            ui.label(px,top+78,"От 0,05 Å",14,ui.DIM)
            ui.label(px,top+104,str(f.over)+" / 96",18,ui.WHITE,true)
            ui.label(px,top+150,"Работа",14,ui.DIM)
            ui.label(px,top+176,sign_text(ui,1000.*f.work,2)+" мэВ",17,ui.WHITE,true,0.,120.)
            ui.label(px,top+222,"Толчков",14,ui.DIM)
            ui.label(px,top+248,str(f.count),17,ui.PALE,true)
            if p.colors:
                for i in 64:
                    var strength=sqrt(i/63.)
                    var col=Color(.038,.148,.41).lerp(Color(.055,.54,.79),minf(strength*1.9,1.))
                    col=col.lerp(Color(1.,.275,.016),clampf(2.*strength-1.,0.,1.))
                    ui.draw_rect(Rect2(px+1.6*i,465,2.,5.),col.linear_to_srgb())
                ui.label(px,492,"0",13,ui.DIM)
                ui.label(px+103,492,"≥ 0,55 Å",13,ui.DIM,false,1.)
        var a=rect.end-Vector2(71,20)
        var width=3.*cell.VIEW.y/cell.camera.size
        ui.draw_line(a,a+Vector2(width,0),ui.PALE,2.)
        for off in [0.,width]:
            ui.draw_line(a+Vector2(off,-3),a+Vector2(off,3),ui.PALE,2.)
        ui.label(a.x+width*.5,a.y-10,"3 Å",14,ui.PALE,false,.5)
    overlay(ui,p,cell,rect,k)
    var v=f.v_ms[k][p.marker]
    var values=ui.fmt(v.x,0)+"    "+ui.fmt(v.y,0)+"    "+ui.fmt(v.z,0)
    ui.label(left,540,"Vxyz, м/с",15,ui.DIM)
    ui.label(left+91,540,values,16,tone,true,0.,260.)
    var residual=f.residual0 if not k else f.residual1
    ui.label(right,540,"Невязка   "+sign_text(ui,residual*1.e6,1)+" мкэВ",15,ui.PALE,false,1.)
    ui.area(rect,"orbit"+str(k),"Щелчок выбирает H₂. Колесо меняет масштаб. Мышь вращает обе копии. F приближает выбранную молекулу.")

func impulse(ui,p):
    ui.box(Rect2(24,571,1392,55),ui.PAPER,12)
    var y=580
    ui.button(Rect2(38,y,39,37),"−","prev","Выбрать предыдущую молекулу.",false,ui.SEA,18)
    ui.label(131,y+25,"H₂   № "+str(p.marker+1),17,ui.WHITE,true,.5)
    ui.button(Rect2(185,y,39,37),"+","next","Выбрать следующую молекулу.",false,ui.SEA,18)
    for k in 6:
        ui.button(Rect2(250+k*54,y,48,37),DIRECTIONS[k],"axis"+str(k),"Направление толчка в координатах образца.",p.axis==k,ui.ICE,16)
    ui.label(601,y+24,"Δv, м/с",15,ui.PALE)
    for k in 5:
        ui.button(Rect2(682+70*k,y,64,37),SPEED_TITLES[k],"amount"+str(k),"Изменение скорости всех точек пути выбранной молекулы.",k==p.speed,ui.ICE,16)
    var ready=p.at==p.last() and not p.replay and p.last()<p.LAST_FS and p.hits.size()<p.ACTIONS
    ui.button(Rect2(1055,y,171,37),"Толкнуть    ↵","kick" if ready else "","Прибавить скорость в правой копии и рассчитать следующие 160 фс. Enter.",false,ui.SUN,17,true)
    ui.button(Rect2(1236,y,167,37),"+ 160 фс","free" if p.last()<p.LAST_FS else "","Продолжить движение без нового воздействия.",false,ui.SEA,16)

func position(t:int,span:int,v:float)->Vector2:
    return Vector2(AREA.position.x+AREA.size.x*t/span,AREA.end.y-AREA.size.y*v/high)

func place(p,x:float)->int:
    return clampi(roundi((x-AREA.position.x)*maxi(1,maxi(p.last(),p.goal))/AREA.size.x),0,p.last())

func curve(ui,p):
    ui.box(Rect2(24,638,1392,166),ui.PAPER,12)
    var span=maxi(1,maxi(p.last(),p.goal))
    var f=p.frames[p.at]
    ui.label(43,669,"При совмещении центров, Å" if p.aligned else "Отклонение от контроля, Å",18,ui.WHITE,true)
    ui.draw_circle(Vector2(382,662),5,ui.SUN)
    ui.label(397,668,"№ "+str(p.marker+1)+"     "+ui.fmt(f.delta[p.marker],3),16,ui.SUN,true)
    ui.draw_circle(Vector2(569,662),5,ui.SEA)
    ui.label(584,668,"Среднеквадратичное     "+ui.fmt(f.rms,3),16,ui.SEA,true)
    ui.label(914,668,("Вычтено   " if p.aligned else "Перенос   ")+ui.fmt(f.drift,4)+" Å",16,ui.SEA if p.aligned else ui.DIM)
    var status="Ожидание толчка"
    if p.running or p.pending:
        status="Расчёт     %d / %d фс"%[p.at,p.goal]
    elif p.replay:
        status="Повтор     %d / %d фс"%[p.at,p.last()]
    elif p.last()>0:
        status="Кадр     %d / %d фс"%[p.at,p.last()]
    ui.label(1394,668,status,17,ui.WHITE,true,1.)
    if upto!=span:
        path=PackedVector2Array()
        average=PackedVector2Array()
        var top=.06
        for row in p.frames:
            top=maxf(top,maxf(row.delta[p.marker],row.rms))
        var step=.1 if top<1. else .25
        high=ceil(top/step)*step
        for row in p.frames:
            path.push_back(position(row.at,span,row.delta[p.marker]))
            average.push_back(position(row.at,span,row.rms))
        upto=span
    for j in 3:
        var v=high*j*.5
        var start=position(0,span,v)
        ui.draw_line(start,Vector2(AREA.end.x,start.y),ui.BORDER,1.)
        ui.label(start.x-16,start.y+5,ui.fmt(v,2),14,ui.DIM,false,1.)
    if span>1:
        for i in 5:
            var x=AREA.position.x+AREA.size.x*.25*i
            ui.label(x,791,str(roundi(span*i/4.))+" фс",14,ui.PALE,false,.5)
    for hit in p.hits:
        var x=position(hit.at,span,0).x
        ui.draw_dashed_line(Vector2(x,AREA.position.y),Vector2(x,AREA.end.y),ui.SUN,1.,3.)
        ui.draw_colored_polygon(PackedVector2Array([Vector2(x-5,684),Vector2(x+5,684),Vector2(x,691)]),ui.SUN)
    if path.size()>=2:
        ui.draw_polyline(path,ui.SUN,2.4,true)
        ui.draw_polyline(average,ui.SEA,2.,true)
    var pos=path[p.at].x
    ui.draw_line(Vector2(pos,AREA.position.y-2),Vector2(pos,AREA.end.y+2),ui.WHITE,1.3)
    ui.draw_circle(path[p.at],4.7,ui.SUN,true,-1,true)
    ui.draw_circle(average[p.at],4.4,ui.SEA,true,-1,true)
    ui.area(AREA.grow(9),"timeline","Перемотка записи. Для нового толчка перейдите в конец клавишей End. Треугольники отмечают моменты воздействия.")

func draw(ui,p):
    for k in 2:
        chamber(ui,p,k)
    impulse(ui,p)
    curve(ui,p)
    var running="Пауза" if p.active() else ("Дальше" if p.goal>p.last() and p.at==p.last() else ("Повтор" if p.at==p.last() and p.last()>0 else "Пуск"))
    var y=819
    ui.button(Rect2(24,y,124,39),running,"play","Пробел останавливает расчёт или включает повтор.",false,ui.SEA,16,true)
    ui.button(Rect2(157,y,115,39),"К старту","first","Показать нулевой момент, сохранив запись.",false,ui.ICE)
    ui.button(Rect2(281,y,99,39),"В конец","last","Перейти к последнему рассчитанному кадру.",false,ui.ICE)
    ui.button(Rect2(405,y,119,39),"Фокус   F","focus","Центрировать обе камеры по выбранной молекуле в контрольной копии.",ui.track,ui.ICE)
    ui.button(Rect2(533,y,99,39),"Вид   H","home","Вернуть исходное положение камеры.")
    ui.button(Rect2(660,y,118,39),"Пример","demo","Открыть готовую запись для 16,5 K и молекулы № 22.")
    ui.button(Rect2(788,y,150,39),"Сбросить   Z","reset","Сохранить изменения и вернуться к тем же начальным позициям и скоростям.")
    ui.button(Rect2(948,y,189,39),"Другие скорости","seed","Сохранить изменения и начать из тех же положений с новым набором скоростей.")
    ui.button(Rect2(1147,y,269,39),"Новый пуск   ·   "+("0,25 фс" if p.origin.steps==2 else "0,5 фс"),"step","Перезапустить с тем же зерном и другим шагом интегрирования.")
    ui.foot("RPMD   ·   Динамика приближённая.     Щелчок  выбор H₂      Enter  толчок      Пробел  пауза      ← →  кадр      S  сохранить")
