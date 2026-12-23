extends "res://board.gd"

const BACK:=Rect2(366,32,144,42)
const IMPORT:=Rect2(82,735,114,42)
const SAVE:=Rect2(204,735,149,42)
const HINT:=Rect2(361,735,124,42)
const POWER:=Rect2(802,583,398,41)
const GO:=Rect2(802,659,238,54)
const RESET:=Rect2(1052,659,148,54)
const GRAPH:=Rect2(802,337,398,148)
const MID:=Vector2(394,397)
const NAMES:=["Контакт","Доза","Точность"]
var m
var scale_a:=53.
var previous:=PackedFloat32Array()

func action(r:Rect2,title:String,primary:=false,enabled:=true):
    var bg:=MINT if primary and enabled else INK
    if r.has_point(pointer) and enabled:
        bg=bg.lightened(.08)
    var letter:=NIGHT if primary else WHITE
    tile(r,bg,9,LINE if not primary or not enabled else Color.TRANSPARENT)
    txt(r.position.x,r.get_center().y+6.,title,17,letter if enabled else GRAY,true,int(r.size.x),HORIZONTAL_ALIGNMENT_CENTER)

# Use the nearest periodic image of the initial position. Keep the two
# chosen trajectories continuous even when they cross a periodic face.
func offset(pos:Vector3,i:int) -> Vector3:
    var start:Vector3=m.first.positions[i]
    var v:Vector3=m.nearest(start-m.middle)+m.nearest(pos-start)
    return Vector3(v.dot(m.basis_x),v.dot(m.basis_y),v.dot(m.axis))*scale_a

func screen(pos:Vector3,i:int)->Vector2:
    var v:=offset(pos,i)
    return MID+Vector2(v.x,-v.y)

func first(i:int)->Vector2:
    return screen(m.first.positions[i],i)

func motion(i:int)->Vector2:
    return screen(m.state.positions[i],i)

func _traces(data:PackedVector3Array,i:int,color:Color):
    if data.size()<2:
        return
    var line:=PackedVector2Array()
    for p in data:
        line.append(screen(p,i))
    draw_polyline(line,Color(NIGHT,.8),5.,true)
    draw_polyline(line,color,2.,true)
    ring(line[0],4.,color,1.8)

func _cue():
    var a:=motion(m.source)
    var b:=motion(m.target)
    var elapsed:bool=m.time>0
    var alpha:=.52+.25*sin(clock*4.)
    if elapsed:
        _traces(m.trace_source,m.source,Color(GOLD,.88))
        _traces(m.trace_target,m.target,Color(MINT,.88))
        var ghost:=screen(m.control.positions[m.target],m.target)
        draw_dashed_line(ghost,b,WHITE,1.5,4.,true,true)
        ring(ghost,24,Color(WHITE,.7),1.2)
        ring(ghost,3,WHITE,2.)
    else:
        var d:=Vector2.from_angle(-m.angle)
        var extent:=minf(179.,a.distance_to(b)-43.)
        var tip:Vector2=a+d*lerpf(47.,maxf(extent,57.),(m.power-m.SPEED_MIN)/(m.SPEED_MAX-m.SPEED_MIN))
        var n:=Vector2(-d.y,d.x)
        for i in 36:
            var u:=Vector2.from_angle(i*PI/18.)
            draw_line(a+u*46.,a+u*(52. if i%3==0 else 49.),Color(GOLD,.48),1.2,true)
        draw_dashed_line(a+d*32.,a+d*265.,Color(GOLD,.44),1.35,6.,true,true)
        draw_line(a+d*34.,tip,GOLD,3.8,true)
        draw_colored_polygon([tip+d*8.,tip+n*8.-d*9.,tip-n*8.-d*9.],GOLD)
        ring(b,40.+alpha*8.,Color(MINT,alpha*.67),1.5)
    ring(a,32.,GOLD,2.)
    ring(b,32.,MINT,2.)
    for info in [[a,"A"],[b,"B"]]:
        draw_circle(info[0],13.,Color(NIGHT,.65),true,-1,true)
        txt(info[0].x-16.,info[0].y+6.,info[1],16,WHITE,true,32,HORIZONTAL_ALIGNMENT_CENTER)

func _plot(rows:PackedFloat32Array,top:float,col:Color,width:float):
    if rows.size()<2:
        return
    var line:=PackedVector2Array()
    for i in rows.size():
        line.append(GRAPH.position+GRAPH.size*Vector2(float(i)/m.DURATION,1.-rows[i]/top))
    draw_polyline(line,col,width,true)
    draw_circle(line[-1],width+2.,col,true,-1,true)

func _history():
    var upper:float=m.maximum*1.35
    for v in m.track:
        upper=maxf(upper,1.14*v)
    for v in previous:
        upper=maxf(upper,1.14*v)
    tile(GRAPH,INK,7,LINE)
    var high:float=GRAPH.end.y-m.maximum*GRAPH.size.y/upper
    var low:float=GRAPH.end.y-m.minimum*GRAPH.size.y/upper
    draw_rect(Rect2(GRAPH.position.x,high,GRAPH.size.x,low-high),Color(MINT,.12))
    for y in [low,high]:
        draw_dashed_line(Vector2(GRAPH.position.x,y),Vector2(GRAPH.end.x,y),Color(MINT,.63),1.,4.)
    for i in range(1,4):
        var x:=GRAPH.position.x+GRAPH.size.x*.25*i
        draw_line(Vector2(x,GRAPH.position.y),Vector2(x,GRAPH.end.y),Color(GRAY,.14),1.)
    _plot(previous,upper,Color(GRAY,.72),1.4)
    _plot(m.track,upper,GOLD if m.finished and not m.hit else MINT,2.4)
    if m.running:
        var cursor:float=GRAPH.position.x+GRAPH.size.x*m.time/m.DURATION
        draw_line(Vector2(cursor,GRAPH.position.y),Vector2(cursor,GRAPH.end.y),Color(WHITE,.4),1.2)
    txt(802,510,"0",14,GRAY)
    txt(983,510,"60",14,GRAY)
    right(1200,510,"120 фс",14,GRAY)

func _draw():
    if not m or m.state.is_empty():
        return
    draw_line(Vector2(752,48),Vector2(752,752),LINE,1.1)
    var logo:=Vector2(100,53)
    for i in 3:
        var a:=Vector2.from_angle(TAU*i/3.-PI*.5)
        draw_circle(logo+a*9.4,6.6,[GOLD,MINT,BLUE][i],true,-1,true)
    txt(130,62,"AXIOM",23,WHITE,true)
    txt(233,61,"/   ИМПУЛЬС",16,GRAY)
    action(BACK,"←  Перенос")
    right(706,61,"32 H₂    ·    %.1f K"%m.state.temperature,16,GRAY)
    ring(MID,279.,Color(LINE,.85),1.2)
    for i in 120:
        var u:=Vector2.from_angle(-PI*.5+i*TAU/120.)
        var size:=10. if i%10==0 else 4.
        draw_line(MID+u*282.,MID+u*(282.+size),GRAY if i%10==0 else LINE,1.25,true)
    ring(MID,286.,GOLD if m.running else MINT,3.,m.time/120.)
    _cue()
    txt(82,131,"Удар",15,GRAY)
    txt(82,159,"A   H₂  %02d"%(m.source+1),18,GOLD,true)
    right(706,131,"Отклик",15,GRAY)
    right(706,159,"B   H₂  %02d"%(m.target+1),18,MINT,true)
    txt(82,661,"%.1f°"%fposmod(rad_to_deg(m.angle),360.),19,WHITE,true)
    draw_line(Vector2(82,681),Vector2(82+scale_a,681),GRAY,1.7)
    for x in [82,82+scale_a]:
        draw_line(Vector2(x,676),Vector2(x,686),GRAY,1.7)
    txt(92+scale_a,687,"1 Å",14,GRAY)
    right(706,661,"%d фс"%m.time,20,WHITE,true)
    right(706,687,"из 120 фс",14,GRAY)
    action(IMPORT,"Открыть",false,not m.running)
    action(SAVE,"Сохранить",false,not m.running)
    action(HINT,"Подсказка",false,not m.running and not m.hit)
    right(706,761,"L = %.3f Å"%m.state.box,16,GRAY)
    for i in 3:
        var done:bool=i<m.level or (i==m.level and m.hit)
        var tone:=MINT if done else GOLD if i==m.level else LINE.lightened(.11)
        var x:=802+i*136
        tile(Rect2(x,55,126,5),tone,2)
        txt(x,93,"0%d   "%(i+1)+NAMES[i],15,tone if i<=m.level else GRAY,i==m.level)
    var title:="Передайте импульс"
    var help1:="Укажите направление на поле."
    var help2:="Сместите B относительно контроля."
    if m.running:
        title="Идёт измерение"
        help1="Белое кольцо показывает центр B"
        help2="в копии образца без удара."
    elif m.finished:
        title=("Три точных удара" if m.level==2 else "Точное попадание") if m.hit else ("Слишком сильно" if m.track[-1]>m.maximum else "Слишком слабо")
        help1="Белое кольцо показывает контроль."
        help2="Результат можно сохранить." if m.hit else "Смените угол или силу удара."
    txt(802,151,title,30,WHITE,true)
    txt(802,188,help1,17,GRAY)
    txt(802,214,help2,17,GRAY)
    txt(802,265,"Цель на 120 фс",16,WHITE,true)
    right(1200,265,"%.3f – %.3f Å"%[m.minimum,m.maximum],18,MINT,true,232)
    txt(802,311,"Смещение B",16,GRAY)
    right(1200,312,"%.3f Å"%m.track[-1],23,GOLD if m.finished and not m.hit else WHITE,true)
    _history()
    txt(802,565,"Прибавка скорости A",16,WHITE,true)
    right(1200,565,"%.4f Å/фс"%m.power,18,GOLD,true)
    var arm:float=(m.power-m.SPEED_MIN)/(m.SPEED_MAX-m.SPEED_MIN)
    var x:float=POWER.position.x+POWER.size.x*arm
    tile(Rect2(802,601,398,5),LINE,2)
    tile(Rect2(802,601,maxf(1.,x-802),5),GOLD,2)
    draw_circle(Vector2(x,603.5),9.,GOLD,true,-1,true)
    draw_circle(Vector2(x,603.5),4.,NIGHT,true,-1,true)
    var next:="Удар" if not m.finished else "Ещё удар"
    if m.hit:
        next="Сначала" if m.level==2 else "Дальше"
    action(GO,"Расчёт…" if m.running else next,true,not m.running)
    action(RESET,"Вернуть")
    var label:="Пробел   ·   удар      ← →   ·   угол      ↑ ↓   ·   сила"
    if not previous.is_empty():
        label="Серая линия — предыдущая попытка"
    if m.hit:
        label="Ещё опыт   ·   R       Сохранить   ·   Ctrl+S"
    txt(802,756,status if not status.is_empty() else label,15,GRAY if status.is_empty() else GOLD)
