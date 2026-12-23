extends RefCounted

var key_cache=[]
var values=PackedFloat64Array()
var lower:=0.
var upper:=0.
var low_count:=0
var high_count:=0
var precision:=2
var unit:=""
var hover_clock:=""
var points=PackedVector2Array()

func paint(s):
    var f=s.current
    if f.is_empty():return
    s.box(Rect2(24,82,936,536),s.PAPER,14,s.BORDER)
    s.box(Rect2(976,82,440,536),s.PAPER,14,s.BORDER)
    s.box(Rect2(24,632,1392,159),s.PAPER,12,s.BORDER)
    scene(s,f)
    if s.section==2:
        path_panel(s,f)
    else:
        info(s,f)
        if s.section==1:goal(s)
        else:target(s,f)
        impulse(s)
    history(s)
    controls(s)

func scene(s,f):
    var x=40
    var which=s.branch
    var list=s.TYPES
    if s.section==1:
        list=["1    Исток","2    № 5009","3    № 5011"]
        which=s.level
    elif s.section==2:
        list=["Без удара","500 м/с","1 200 м/с"]
        which=s.qbranch
    for i in list.size():
        var w=([103,70,134,148][i] if s.section==0 else 128)
        var tip="Загрузить запись"
        if s.section==0:
            tip=["Собрать свободный образец с охлаждением","Рассчитать те же начальные скорости без теплоотвода","500 м/с по H₂ № 24 в 10 пс","1 200 м/с по H₂ № 24 в 10 пс"][i]
        s.button(Rect2(x,94,w,33),list[i],"demo"+str(i),tip,which==i,s.SEA,14)
        x+=w+7
    if s.section==2:
        var name="Исток" if s.qsource=="demo" else ("Свой" if s.qsource=="" else "№ "+s.qsource)
        s.button(Rect2(446,94,105,33),name,"qpick","Выбрать другой старт из серии   ·   PgUp / PgDn",true,s.ICE,14)
        s.button(Rect2(557,94,53,33),"A","qdemo","Вернуться к демонстрационному образцу A",false,s.ICE,14)
    var state=["Центры","Плотность" if s.section!=2 else "Облако","Соседи"]
    for i in 3:
        s.button(Rect2(617+110*i,94,104,33),state[i],"mode"+str(i),
            ["Центры молекул параводорода","Проекция плотности отдельного пакета   ·   C" if s.section!=2 else "Показать все срезы на начале или конце записи   ·   C","Выделить соседей на расстоянии до 5,5 Å   ·   B"][i],i==s.mode,s.ICE,14)
    s.draw_line(Vector2(41,140),Vector2(942,140),s.BORDER)
    # Coordinates are orthographic. All handles are drawn in screen space.
    var a=s.AREA.position
    var v=s.stages
    var center=a+s.AREA.size*.5
    for j in [3,2,1]:
        s.draw_circle(center,66*j,Color(s.SEA,.015))
    s.draw_texture_rect(v.get_texture(),s.AREA,false)
    if s.trail:
        tracer(s,f)
    if s.mode==2:
        var p=a+v.screen(v.centers[s.marker])
        for i in v.neighbors:
            var other=a+v.screen(v.centers[i])
            if s.AREA.grow(-28).has_point(p) and s.AREA.grow(-28).has_point(other):
                s.draw_dashed_line(p,other,Color(s.ICE,.55),1.2,5.)
    if s.hover>=0 and s.marker!=s.hover and s.section!=1:
        mark(s,s.hover,s.WHITE,false)
    mark(s,s.marker,s.SUN,true)
    var fs=f.at
    var status
    var active_color=s.SEA
    if s.section==2:
        status="Пути  ·  RPMD"
        active_color=s.ICE
    elif s.system.running or s.system.pending:
        status="Расчёт"
    elif s.section==1:
        status="Попытка  ·  6 пс"
    elif s.system.plan.release==0:
        status="Без охлаждения"
        active_color=s.SUN
    elif fs<s.system.plan.release:
        status="Отвод энергии"
        active_color=s.ICE
    else:
        status="Без теплоотвода"
    s.box(Rect2(40,153,190,92),Color(s.BASE,.72),10)
    s.draw_circle(Vector2(58,176),4,active_color)
    s.label(72,182,status,15,active_color,true)
    s.label(54,222,s.fmt(fs/1000.,2)+" пс",27,s.WHITE,true,0.,170.)
    if s.section==2:
        var t="Крайние кадры  ·  C"
        if s.mode==1 and not s.quantum.cloud().is_empty():t=str(s.quantum.p*96)+" точек"
        s.label(941,173,t,15,s.ICE,true,1.)
    else:
        var w=s.system.plan.width
        s.label(940,173,"σ   "+s.fmt(w)+" Å",16,s.PALE,true,1.)
        var step=1./s.system.plan.steps/(2 if fs<500 else 1)
        s.label(940,198,"Δt   "+s.fmt(step,4 if step<.125 else (3 if step<.5 else 2))+" фс",14,s.DIM,false,1.)
    axis(s)
    var length=5.
    if v.radius_A>=120.:length=50.
    if v.radius_A>=1000.:length=500.
    if v.radius_A<21.:length=2.
    var w=length*490./v.radius_A
    var end=Vector2(923,589)
    s.draw_line(end-Vector2(w,0),end,s.PALE,1.6)
    for i in [0,w]:
        s.draw_line(end-Vector2(i,4),end-Vector2(i,-4),s.PALE,1.6)
    s.label(923-w*.5,576,str(int(length))+" Å",14,s.PALE,false,.5)
    var caption=""
    if s.section==0:
        if s.branch==-1:caption="Свой опыт    ·    "+s.physics.origin.get_file()
        elif s.branch==1:caption="Все исходные скорости сохранены   ·   τ = ∞"
        elif f.at<s.system.plan.release:caption="Охлаждение до 10 пс   ·   τ = "+str(20 if fs<500 else 800)+" фс"
        elif f.count:caption="Толчок   ·   H₂ № %d    /    %s м/с"%[s.system.events[f.count-1].molecule,s.fmt(s.system.events[f.count-1].delta.length(),0)]
        else:caption="Свободный образец    ·    96 H₂"
    elif s.section==1:caption="Цель   ·   H₂ № "+str(s.target+1)
    else:caption="4,2 K    ·    "+str(s.quantum.p)+" срезов    ·    без стенок" if s.qbranch>=0 else "Свободный образец    ·    "+s.fmt(s.quantum.temperature,1)+" K"
    s.box(Rect2(286,577,410,29),Color(s.PAPER,.84),9)
    s.label(491,597,caption,16,s.PALE,false,.5,394.)

func mark(s,i:int,color:Color,selected:bool):
    var v=s.stages
    var p=s.AREA.position+v.screen(v.centers[i])
    var min_x=72.
    var max_x=907.
    var min_y=196.
    var max_y=557.
    var visible=s.AREA.grow(-24.).has_point(p) and p.y>=166. and not v.camera.is_position_behind(v.centers[i])
    var text="№ "+str(i+1)
    if not visible:
        if not selected:return
        var mid=s.AREA.get_center()
        var d=p-mid
        var t=minf((max_x-mid.x)/maxf(1.,absf(d.x)),(max_y-mid.y)/maxf(1.,absf(d.y)))
        p=mid+d*minf(1.,t)
        p.y=clampf(p.y,min_y,max_y)
        var u=d.normalized()
        s.draw_colored_polygon(PackedVector2Array([p+u*21,p+u.orthogonal()*6,p-u.orthogonal()*6]),color)
    else:
        var r=maxf(12.,v.picking_radius*490./33.*(1.12 if selected else 1.)+4.)
        s.draw_arc(p,r,0.,TAU,64,Color(s.BASE,.9),4.,true)
        s.draw_arc(p,r,0.,TAU,64,color,2.,true)
    var side=-1 if p.x>821. else 1
    var a=Vector2(clampf(p.x+side*54.,min_x,max_x),clampf(p.y-39.,178.,max_y))
    s.draw_line(p.lerp(a,.35),a,color,1.3,true)
    s.box(Rect2(a-Vector2(31.,14.),Vector2(62.,28.)),s.BASE,8,Color(color,.9))
    s.label(a.x,a.y+5,text,15,color,true,.5)

func axis(s):
    var base=Vector2(100,553)
    var basis=s.stages.camera.global_basis.inverse()
    for i in 3:
        var d=basis*[Vector3.RIGHT,Vector3.FORWARD,Vector3.UP][i]
        var dir=Vector2(d.x,-d.y)
        var col=[s.SUN,s.SEA,s.ICE][i]
        s.draw_line(base,base+dir*36,col,1.7,true)
        s.draw_circle(base+dir*36,2.4,col)
        s.label(base.x+dir.x*49,base.y+dir.y*49+5,"XYZ"[i],14,col,true,.5)
    s.draw_circle(base,3.8,s.PALE)

func tracer(s,f):
    var u=s.system
    if u.at<2:return
    var from=maxi(0,u.at-170)
    var prev=Vector2.ZERO
    var clip=s.AREA.grow(-14)
    for j in range(from,u.at+1):
        var a=u.frames[j]
        var r=a.r[s.marker]-a.center+f.center
        var p=s.AREA.position+s.stages.point(r)
        if j>from and clip.has_point(p) and clip.has_point(prev) and minf(p.y,prev.y)>159.:
            var alpha=.08+.84*(j-from)/float(u.at-from)
            s.draw_line(prev,p,Color(s.SUN,alpha),2.,true)
            if j%15==0:s.draw_circle(p,2.3,Color(s.SUN,alpha))
        prev=p

func info(s,f):
    s.label(1000,118,"Группа",16,s.PALE)
    s.label(1142,118,"Радиус Rg",16,s.PALE)
    s.label(1279,118,"E / (N kB)",16,s.PALE)
    s.label(1000,154,str(f.largest)+" / 96",25,s.SEA,true,0.,127.)
    s.label(1142,154,s.fmt(f.radius,2 if f.radius<100. else 0)+" Å",24,s.WHITE,true,0.,124.)
    s.label(1279,154,s.fmt(f.total,2 if absf(f.total)<100. else 1)+" K",24,s.SEA if f.total<0 else s.SUN,true,0.,121.)
    s.draw_line(Vector2(996,175),Vector2(1396,175),s.BORDER)
    s.area(Rect2(996,90,134,78),"info_size","Самая большая связная группа, порог расстояния 5,5 Å. Влияет только на показания.")
    s.area(Rect2(1130,90,136,78),"info_radius","Среднеквадратичное расстояние от центра масс всех 96 молекул")
    s.area(Rect2(1268,90,138,78),"info_energy","Энергия на молекулу, включая локализацию. Ноль — разнесённые неподвижные молекулы. K здесь единица энергии.")

func target(s,f):
    var id=s.marker
    var plan=s.physics.plan
    s.draw_circle(Vector2(1006,207),6,s.SUN)
    s.label(1022,215,"H₂  № "+str(id+1),23,s.WHITE,true)
    s.button(Rect2(1176,190,40,32),"−","prior","Предыдущая молекула")
    s.button(Rect2(1222,190,40,32),"+","next","Следующая молекула")
    s.button(Rect2(1270,190,124,32),"На краю","outer","Выбрать самую далёкую от центра H₂")
    s.label(1000,252,"p⁺  %d, %d     ·     e⁻  %d, %d"%[plan.p[2*id],plan.p[2*id+1],plan.e[2*id],plan.e[2*id+1]],16,s.PALE,false,0.,260.)
    s.button(Rect2(1270,229,124,32),"История","trace","Открыть захват электрона и образование H₂   ·   T")
    s.label(1000,292,"Ближайшая H₂",16,s.DIM)
    s.label(1393,292,s.fmt(s.stages.smallest)+" Å",18,s.WHITE,true,1.)
    s.label(1000,323,"Скорость относительно центра",16,s.DIM)
    s.label(1393,323,s.fmt((f.v[id]-f.drift).length(),0)+" м/с",18,s.WHITE,true,1.)
    s.label(1000,352,"Соседей до 5,5 Å",16,s.DIM)
    s.label(1393,352,str(s.stages.neighbors.size()),18,s.ICE,true,1.)
    s.draw_line(Vector2(996,373),Vector2(1396,373),s.BORDER)

func goal(s):
    var col=s.SUN
    var best=s.high_scores[s.level]
    s.label(1000,212,"Отделить H₂ № %d"%(s.target+1),22,s.WHITE,true)
    s.label(1391,212,"до %d м/с"%s.BUDGETS[s.level],16,s.SUN,true,1.)
    s.label(1000,246,"Через 6 пс до неё должно быть не меньше",16,s.PALE)
    s.label(1000,271,"10 Å. Оставьте остальные 95 вместе.",16,s.PALE)
    var status="Выберите скорость толчка"
    match s.challenge:
        "running":status="Расчёт движения…" if s.game.running else "На паузе"
        "retained":status="Молекула вернулась"
        "missed":status="Условия не выполнены"
        "over":status="Улетела, но превышен лимит"
        "won":
            status="Получилось!   %d м/с"%s.attempt
            col=s.SEA
    s.box(Rect2(995,289,400,80),Color(col,.07),9,Color(col,.26))
    s.label(1009,318,status,18,col,true,0.,368.)
    s.label(1009,348,"До соседа   "+s.fmt(s.stages.smallest)+" Å",15,s.PALE)
    s.label(1378,348,"Рекорд   "+(str(best)+" м/с" if best>0 else "—"),15,s.PALE,false,1.)

func impulse(s):
    var stage=s.section==1
    var locked=s.system.running or s.system.pending
    var usable=not locked and (stage or (s.system.at*20<200000 and s.current.count<256))
    s.label(1000,411,"Следующий толчок" if not stage else "Добавка скорости",18,s.WHITE,true)
    s.label(1392,412,str(s.speed)+" м/с",24,s.SUN,true,1.)
    s.button(Rect2(997,430,51,40),"−","slow" if usable else "","Уменьшить на 25 м/с   ·   −")
    s.button(Rect2(1338,430,54,40),"+","fast" if usable else "","Увеличить на 25 м/с   ·   +")
    var x=s.SLIDER.position.x
    var y=s.SLIDER.get_center().y
    var w=s.SLIDER.size.x
    s.box(Rect2(x,y-3,w,6),s.BORDER,3)
    var r=(s.speed-100)/1900.
    s.box(Rect2(x,y-3,w*r,6),s.SUN,3)
    if stage:
        var a=x+(s.BUDGETS[s.level]-100)/1900.*w
        s.draw_line(Vector2(a,y-10),Vector2(a,y+10),s.SEA,2.,true)
    s.draw_circle(Vector2(x+w*r,y),8,s.SUN,true,-1.,true)
    s.draw_circle(Vector2(x+w*r,y),3,s.BASE)
    if usable:s.area(s.SLIDER.grow(4),"speed","Изменить добавку скорости от 100 до 2 000 м/с")
    if stage:
        s.label(1000,509,"Направление",16,s.DIM)
        s.label(1392,509,"От центра наружу",16,s.WHITE,true,1.)
        s.button(Rect2(997,541,179,53),"Ещё раз  ·  Z","retry" if s.challenge!="ready" else "","Вернуться к состоянию перед ударом")
        s.button(Rect2(1185,541,207,53),"Следующий" if s.challenge=="won" else "Удар   ↵",
            ("next_level" if s.challenge=="won" else "fire") if usable else "","Сменить образец" if s.challenge=="won" else "Запустить движение на 6 пс",false,s.SEA if s.challenge=="won" else s.SUN,17,true)
    else:
        var p=997
        for i in 8:
            var dw=[83,74,35,35,35,35,35,35][i]
            s.button(Rect2(p,488,dw,34),s.AXES[i],"axis"+str(i) if usable else "",
                "Направление толчка в координатах модели",i==s.axis,s.SUN,14)
            p+=dw+4
        s.button(Rect2(997,541,150,53),"+ 2 пс","more" if usable else "","Продолжить от конца всей записи на 2 пс")
        s.button(Rect2(1156,541,236,53),"Толкнуть    ↵","fire" if usable else "","Ударить сейчас и рассчитать следующие 6 пс. Исходная запись останется на диске.",false,s.SUN,17,true)

func path_panel(s,f):
    var q=s.quantum
    s.label(999,121,"Пути  ·  "+s.fmt(q.temperature,1)+" K",22,s.WHITE,true)
    s.label(1393,120,str(q.p)+" срезов",17,s.ICE,true,1.)
    s.label(999,157,"Открытое пространство   /   RPMD",16,s.DIM)
    s.draw_line(Vector2(997,176),Vector2(1394,176),s.BORDER)
    var data=[["Группа центроидов",str(f.largest)+" / 96"],["Средняя группа на срезе",s.fmt(f.mean,2)],
        ["Срезов с целой группой",s.fmt(f.whole*100.,1)+" %"],
        ["Радиус образца",s.fmt(f.radius)+" Å"],["Радиус пути",s.fmt(f.spread,3)+" Å"],
        ["Работа толчка",s.fmt(q.work*1000.,3)+" мэВ"],["Невязка энергии",s.fmt(f.residual*1.e6,2)+" мкэВ"]]
    for j in data.size():
        s.label(999,210+j*34,data[j][0],16,s.PALE)
        s.label(1393,210+j*34,data[j][1],18,s.SEA if j<3 else s.WHITE,true,1.)
    s.draw_line(Vector2(997,442),Vector2(1394,442),s.BORDER)
    s.label(999,475,"Толчок по H₂ № %d"%(q.marker+1) if q.speed>.1 else "Движение без удара",18,s.SUN,true)
    s.label(1392,475,s.fmt(q.speed,0)+" м/с",17,s.SUN,true,1.)
    s.label(999,505,"Сосед H₂ № %d"%(s.marker+1),16,s.PALE)
    s.label(1393,505,s.fmt(s.stages.smallest)+" Å",18,s.WHITE,true,1.)
    s.button(Rect2(996,536,191,55),"К первому кадру","cloud_first","Показать 96 путей перед движением",q.at==0,s.ICE)
    s.button(Rect2(1197,536,198,55),"К последнему","cloud_last","Показать 96 путей в конце движения",q.at==q.last(),s.ICE)

func series(s):
    var u=s.system
    var stamp=[u,s.section,s.marker if s.curve==3 else -1,s.curve,0 if s.section==2 else u.revision]
    if stamp==key_cache and values.size()==u.frames.size() and points.size()==values.size():return
    if key_cache!=stamp or values.size()>u.frames.size():
        values.clear()
        key_cache=stamp
    points.clear()
    lower=INF
    upper=-INF
    var plot=s.PLOT
    precision=0 if s.curve==1 else 2
    unit=[" K",""," Å"," Å"][s.curve]
    for j in range(values.size(),u.frames.size()):
        var f=u.frames[j]
        var y
        match s.curve:
            0:y=f.potential if s.section==2 else f.total
            1:y=f.largest
            2:y=f.radius
            3:
                y=INF
                for i in 96:
                    if i!=s.marker:y=minf(y,f.r[i].distance_to(f.r[s.marker]))
        values.append(y)
    # Compute both bounds for packed arrays, also in export templates.
    for y in values:
        lower=minf(lower,y)
        upper=maxf(upper,y)
    if s.curve==0 and s.section!=2 and lower<30.:
        upper=minf(upper,maxf(40.,lower+45.))
    if upper-lower<.001:
        upper+=1.
        lower-=1.
    if s.curve==1:
        lower=maxf(0.,floorf(lower)-1.)
        upper=minf(96.,ceilf(upper)+1.)
    else:
        lower=floorf(lower*10.)*.1
        upper=ceilf(upper*10.)*.1
    for j in values.size():
        points.append(Vector2(plot.position.x+plot.size.x*j/maxi(1,u.last()),
            plot.end.y-plot.size.y*clampf((values[j]-lower)/(upper-lower),0.,1.)))

func history(s):
    series(s)
    var plot=s.PLOT
    var u=s.system
    var f=s.current
    var active=s.SUN if s.curve==3 else s.SEA
    var x=40
    for j in 4:
        var w=[111,99,94,142][j]
        var name=s.METRICS[j]
        if j==0 and s.section==2:name="Потенциал"
        s.button(Rect2(x,644,w,32),name,"metric"+str(j),
            ["Потенциальная энергия на молекулу, K" if s.section==2 else "Сумма кинетической энергии, энергии локализации и взаимодействия на молекулу, K","Крупнейшая связная группа","Радиус инерции центров молекул","Расстояние от выбранной молекулы до ближайшего соседа"][j],
            s.curve==j,active,14)
        x+=w+7
    s.label(524,668,s.fmt(values[u.at],precision)+unit,20,active,true)
    if s.curve==0 and s.section!=2 and values[0]>upper:
        s.label(721,666,"Старт   +"+s.fmt(values[0],1)+" K вне шкалы",14,s.DIM)
    var fs=10 if s.section==2 else 20
    var duration=u.last()*fs
    s.label(1393,667,s.fmt(f.at/1000.,2)+"   /   "+s.fmt(duration/1000.,2)+" пс",17,s.WHITE,true,1.)
    if s.section!=2 and u.plan.release>0:
        var px=plot.position.x+plot.size.x*minf(1.,u.plan.release/float(maxi(1,duration)))
        s.draw_rect(Rect2(plot.position,Vector2(px-plot.position.x,plot.size.y)),Color(s.ICE,.055))
        if px<plot.end.x:
            s.draw_dashed_line(Vector2(px,plot.position.y),Vector2(px,plot.end.y),s.ICE,1.3,4.)
            s.label(clampf(px,110.,1330.),785,"Охлаждение выкл.",13,s.ICE,false,.5)
    for i in [0.,1.]:
        var y=plot.position.y+plot.size.y*i
        s.draw_line(Vector2(plot.position.x,y),Vector2(plot.end.x,y),s.BORDER)
        s.label(75,y+5,s.fmt(upper if i==0 else lower,mini(1,precision)),13,s.PALE,false,1.,46.)
    if lower<0 and upper>0:
        var zero=plot.end.y-plot.size.y*(-lower)/(upper-lower)
        s.draw_line(Vector2(plot.position.x,zero),Vector2(plot.end.x,zero),Color(s.DIM,.63))
        if absf(zero-plot.end.y)>14.:s.label(75,zero+4,"0",13,s.DIM,false,1.)
    if points.size()>1:s.draw_polyline(points,active,2.4,true)
    var p=points[u.at]
    s.draw_line(Vector2(p.x,plot.position.y-3),Vector2(p.x,plot.end.y+2),s.WHITE,1.3)
    s.draw_circle(p,4.2,s.WHITE,true,-1.,true)
    if s.section<2:
        for h in u.events:
            s.draw_circle(Vector2(points[int(h.at/20)].x,plot.position.y),4,s.SUN)
    var tip="Перемотка по записи   ·   ←   →   один кадр   ·   Shift   десять кадров"
    if plot.has_point(s.cursor):
        var id=clampi(roundi((s.cursor.x-plot.position.x)*u.last()/plot.size.x),0,u.last())
        tip=s.fmt(id*fs/1000.,2)+" пс    ·    "+s.fmt(values[id],precision)+unit+"    ·    Щелчок для перехода"
        s.draw_circle(points[id],5,active)
    s.area(plot.grow(4),"time",tip)

func controls(s):
    var u=s.system
    var playing=u.playing or (s.section<2 and u.running)
    var label="Пауза" if playing else ("Повтор" if u.at==u.last() else "Пуск")
    if s.section==1 and s.challenge=="running" and not playing:label="Дальше"
    if s.section==0 and not playing and u.at==u.last() and u.last()<u.goal:label="Дальше"
    s.button(Rect2(24,805,128,45),label+"    ␣","play","Пробел",false,s.SEA,16,true)
    var opts=[["К началу","start","Вернуться к началу записи   ·   Home",false],
        ["Отключение","release","Последний кадр подготовки до свободного движения",false],
        ["К концу","end","Перейти к концу записи   ·   End",false],
        [["0,3×","1×","2×","5×","10×"][s.rate],"rate","Скорость воспроизведения",false],
        ["След","trail","Траектория выбранной H₂ относительно центра масс",s.trail],
        ["Фокус","focus","Удерживать выбранную молекулу в центре   ·   F",s.follow],
        ["Все 96","wide","Подобрать масштаб по самым далёким молекулам   ·   A",s.wide],
        ["Вращать","spin","Медленное вращение камеры   ·   R",s.spin],
        ["Сброс вида","home","Вернуть исходный ракурс   ·   H",false]]
    if s.section==2:opts[1]=["К H₂","outer","Найти молекулу, получившую толчок",false]
    var x=161
    for j in opts.size():
        var w=[104,128,96,72,81,91,92,105,124][j]
        s.button(Rect2(x,805,w,45),opts[j][0],opts[j][1],opts[j][2],opts[j][3],s.ICE,14)
        x+=w+7
    if s.section==1:
        s.button(Rect2(x,805,1416-x,45),"В лабораторию","copy" if not u.pending and not u.running else "","Сохранить попытку и продолжить с любыми воздействиями",false,s.SUN)
    elif s.section==2:
        s.button(Rect2(x,805,1416-x,45),"Камера к H₂","face","Повернуть вид к выбранной молекуле",false,s.ICE)
    else:
        s.button(Rect2(x,805,1416-x,45),"Отменить удар","reset" if not u.pending and not u.running and u.events.size() else "","Вернуться к состоянию перед последним ударом   ·   Z",false,s.SUN)
