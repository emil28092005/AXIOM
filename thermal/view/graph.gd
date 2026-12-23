extends RefCounted

const AREA=Rect2(94,669,1280,102)
const MARKERS=["Пик 006","Энергия","Окружение","Пары  g(r)"]
const HELP=[
    "Интенсивность (0, 0, 6), усреднённая по срезам. Это мера порядка вдоль оси z.",
    "Оценка кинетической энергии на молекулу, делённая на kᵦ. Единица здесь кельвин.",
    "Число центроидов с окружением ГПУ или ГЦК по строгому критерию общих соседей.",
    "Распределение расстояний между парами, усреднённое за весь измерительный участок."
]
var metric:=0
var curve_cache={}
var maximum:=1.
var low:=0.
var hover:=-1.

func value(row:Dictionary)->float:
    match metric:
        0:return row.i
        1:return row.k
        2:return row.hcp+row.fcc
    return 0.

func sample_value(rec,t:int)->String:
    if metric==3:
        if rec.radial.size()!=128 or hover<0.:
            return "—"
        var j=clampi(int(hover*128),0,127)
        return ("%.2f"%rec.radial[j]).replace(".",",")
    if t<rec.trace[0].at or t>rec.last_sweep:
        return "—"
    var d=rec.trace[rec.nearest(t)]
    var v=value(d)
    if metric==0:
        return ("%.3f"%v).replace(".",",")
    if metric==1:
        return ("%.1f K"%v).replace(".",",")
    return "%d / 96"%int(v)

func coord(y)->float:
    return AREA.end.y-AREA.size.y*clampf((y-low)/(maximum-low),0.,1.)

func polyline(rec,span:int)->PackedVector2Array:
    var key=[rec.get_instance_id(),rec.last_sweep,span,metric,maximum,low]
    if curve_cache.has(key):
        return curve_cache[key]
    var curve=PackedVector2Array()
    if metric==3:
        for i in rec.radial.size():
            curve.append(Vector2(AREA.position.x+AREA.size.x*(i+.5)/128.,coord(rec.radial[i])))
    else:
        for row in rec.trace:
            curve.append(Vector2(AREA.position.x+AREA.size.x*row.at/span,coord(value(row))))
    if curve_cache.size()>28:
        curve_cache.clear()
    curve_cache[key]=curve
    return curve

func place(ui,x:float)->int:
    return clampi(roundi((x-AREA.position.x)/AREA.size.x*ui.span()*.1)*10,0,ui.span())

func draw(ui):
    ui.box(Rect2(24,602,1392,202),ui.PAPER,13)
    var x=40
    for i in 4:
        var w=[124,119,145,128][i]
        ui.button(Rect2(x,613,w,32),MARKERS[i],"chart"+str(i) if i!=3 or ui.a().final and ui.b().final else "",HELP[i],i==metric,ui.ICE,15)
        x+=w+7
    if metric!=3 and ui.different_lengths():
        ui.button(Rect2(603,613,219,32),"Ось   ·   "+("Проценты" if ui.relative else "Проходы"),"axis",
                "Сравнить на одной доле каждого расчёта или на одном номере прохода.",ui.relative,ui.ICE,15)
    maximum=[1.,100.,96.,3.][metric]
    low=0.
    if metric==1:
        for rec in ui.shown:
            for d in rec.trace:
                maximum=maxf(maximum,ceil(d.k/10.)*10.)
                low=minf(low,floor(d.k/10.)*10.)
    elif metric==3:
        for rec in ui.shown:
            for val in rec.radial:
                maximum=maxf(maximum,ceil(val*2.)/2.)
    var span=ui.span()
    var fraction=ui.t/float(span)
    hover=clampf((ui.cursor.x-AREA.position.x)/AREA.size.x,0.,1.) if AREA.grow(10).has_point(ui.cursor) else -1.
    var at=ui.t
    if hover>=0.:
        at=place(ui,ui.cursor.x)
    var colors=[ui.SEA,ui.SUN]
    var readout=ui.fmt(.05*clampi(int(hover*128),0,127)+.025,3)+" Å" if metric==3 and hover>=0. else ("До 6,4 Å" if metric==3 else "Проход   "+str(at))
    if metric!=3 and ui.normalized():
        readout=ui.fmt(100.*at/span,1)+" %"
    ui.label(1070,635,readout,16,ui.WHITE,true,1.)
    for arm in 2:
        var px=1110+arm*150
        ui.draw_circle(Vector2(px,629),5,colors[arm],true,-1,true)
        var rec=ui.shown[arm]
        var s=sample_value(rec,ui.step_for(rec,at))
        if metric==3 and hover<0.:
            s=ui.deg(rec.temperature)+" K"
        ui.label(px+14,635,s,17,colors[arm],true)
    if metric!=3 and not ui.normalized() and ui.a().warm==ui.b().warm and ui.a().warm>0:
        var size=AREA.size.x*ui.a().warm/span
        ui.draw_rect(Rect2(AREA.position,Vector2(size,AREA.size.y)),Color(ui.ICE,.055))
        var x0=AREA.position.x+size
        ui.draw_dashed_line(Vector2(x0,AREA.position.y),Vector2(x0,AREA.end.y),ui.DIM,1.,4.)
        ui.label(AREA.position.x,661,"Прогрев",12,ui.DIM)
        ui.label(x0+10,661,"Измерения",12,ui.DIM)
    for i in 3:
        var v=low+(maximum-low)*i/2.
        var y=coord(v)
        ui.label(AREA.position.x-14,y+5,ui.deg(v),14,ui.DIM,false,1.)
        ui.draw_line(Vector2(AREA.position.x,y),Vector2(AREA.end.x,y),ui.BORDER,1.)
    for i in 5:
        var px=AREA.position.x+AREA.size.x*i/4.
        var tick=str(25*i)+" %" if ui.normalized() else str(roundi(i*span/4.))
        ui.label(px,792,ui.fmt(i*1.6,1) if metric==3 else tick,14,ui.DIM,false,.5)
    for arm in 2:
        var rec=ui.shown[arm]
        var curve=polyline(rec,rec.steps if ui.normalized() else span)
        if curve.size()>1:
            ui.draw_polyline(curve,Color(colors[arm],.91),2.1,true)
    if metric!=3 or hover>=0.:
        var pos=AREA.position.x+AREA.size.x*(hover if metric==3 else fraction)
        ui.draw_line(Vector2(pos,AREA.position.y-4),Vector2(pos,AREA.end.y+2),ui.WHITE,1.4)
        if metric!=3:
            ui.draw_circle(Vector2(pos,AREA.end.y),5,ui.WHITE,true,-1,true)
            if hover>=0.:
                var hpos=AREA.position.x+AREA.size.x*hover
                ui.draw_line(Vector2(hpos,AREA.position.y),Vector2(hpos,AREA.end.y),ui.PALE,1.)
        for arm in 2:
            var rec=ui.shown[arm]
            var sweep=ui.step_for(rec,ui.t)
            if metric!=3 and (sweep>rec.last_sweep or sweep<rec.trace[0].at):
                continue
            var point=rec.radial[clampi(int(hover*128),0,127)] if metric==3 else value(rec.trace[rec.nearest(sweep)])
            ui.draw_circle(Vector2(pos,coord(point)),4.3,colors[arm],true,-1,true)
    if metric!=3:
        ui.area(AREA.grow(9),"scrub","Щёлкните на графике или перетащите указатель, чтобы выбрать проход Монте-Карло.")
    else:
        ui.area(AREA.grow(9),"inspect","Наведите на кривую, чтобы увидеть g(r) для двух условий. Значение 1 соответствует равномерному газу.")
