extends "res://board.gd"

const AREA := Rect2(48,130,768,512)
const RETURN := Rect2(278,32,144,42)
const SWITCH := Rect2(430,32,70,42)
var available:=""
const HUNT := Rect2(508,32,110,42)
const LAB := Rect2(626,32,190,42)
const MAIN := Rect2(886,681,348,54)
const CSV := Rect2(672,703,144,42)
const PAUSE := Rect2(48,703,118,45)
const RESET := Rect2(659,703,157,45)
const PICKS := [Rect2(886,115,82,43),Rect2(974,115,82,43),Rect2(1062,115,82,43),Rect2(1150,115,84,43)]
const SIGNALS := [Rect2(886,329,348,104),Rect2(886,441,348,104),Rect2(886,553,348,104)]
const TOOLS := [Rect2(886,363,108,48),Rect2(1006,363,108,48),Rect2(1126,363,108,48)]
const TINTS := [MINT,GOLD,BLUE]
var m
var brush := 0

static func display_position(pos: Vector2) -> Vector2:
    return AREA.position+(pos-Vector2(15.5,15.5))*4.

static func cell(pos: Vector2) -> Vector2:
    return (pos-AREA.position)/4.+Vector2(15.5,15.5)

func keycap(rect: Rect2, s: String, on := false, main := false, active := true, size := 16):
    var hot: bool = active and rect.has_point(pointer)
    var fg:=MINT if on else WHITE
    var back:=ACTION if on else (LINE if hot else INK)
    var edge:=MINT if hot or on else LINE
    if main and active:
        back=MINT.lightened(.11) if hot else MINT
        edge=back
        fg=NIGHT
    if not active:
        fg=GRAY.darkened(.23)
    tile(rect,back,9,edge)
    txt(rect.position.x,rect.get_center().y+size*.35,s,size,fg,true,int(rect.size.x),HORIZONTAL_ALIGNMENT_CENTER)

func sample_label() -> String:
    # AXV transfers the measured molar volume. The original molecule count
    # is not encoded and differs between the laboratory's 32 and 96 H2 cells.
    if m.medium.role=="EOS_T":return "T постоянна"
    if m.medium.role=="EOS_S":return "При S = const"
    return ("%.3f см³/моль  ·  %d срезов" % [m.medium.volume,m.medium.beads]).replace(".",",")

func draw_header():
    draw_line(Vector2(851,36),Vector2(851,761),LINE,1.1)
    var logo:=Vector2(64,53)
    for i in 3:
        draw_circle(logo+Vector2.from_angle(TAU*i/3.-PI*.5)*9.4,6.6,[GOLD,MINT,BLUE][i],true,-1,true)
    txt(92,62,"AXIOM",23,WHITE,true)
    txt(194,61,"/   ЭХО",17,GRAY)
    keycap(RETURN,"←  Перенос")
    keycap(SWITCH,available,false,false,available!="",14)
    keycap(HUNT,"Поиск",not m.sandbox)
    keycap(LAB,"Свободный режим",m.sandbox)
    var caption: String = "Волна и отражения" if m.sandbox or m.revealed else "Падающая волна"
    txt(48,111,caption,16,WHITE,true)
    for i in 2:
        var x := 282+142*i
        draw_circle(Vector2(x,106),5,[MINT,GOLD][i],true,-1,true)
        txt(x+13,111,["Сжатие","Разрежение"][i],15,GRAY)
    right(816,111,"%.3f мкс" % m.info.time_us,16,WHITE,true)
    draw_rect(AREA.grow(.5),Color("2d495f"),false,1.0)
    for i in range(10):
        var x:=48+80*i
        draw_line(Vector2(x,642),Vector2(x,650),GRAY,1.)
        txt(x-20,670,str(i*2),14,GRAY,false,40,HORIZONTAL_ALIGNMENT_CENTER)
    right(816,670,"мм",14,GRAY)
    for i in range(1,7):
        var y:=130+80*i
        draw_line(Vector2(41,y),Vector2(48,y),GRAY,1.)
        right(34,y+5,str(i*2),14,GRAY,false,30)
    if m.medium.role=="":
        txt(886,54,"Параводород",24,WHITE,true)
        right(1234,53,"4,2 K",17,MINT,true)
        txt(886,91,"Объём на моль",15,GRAY)
        right(1234,91,sample_label(),15,GRAY,false,250)
    else:
        var ref:bool=m.medium.role.begins_with("EOS_")
        var label: String="Жидкость  ·  NIST" if ref else ("Из 60 K" if m.medium.start=="hot" else "Из 4,2 K")
        var p:float=m.medium.pressure
        var pressure=("%.3f кПа"%(p*1000.) if p<1. else "%.4f МПа"%p).replace(".",",")
        var temperature=("%.1f K"%m.medium.T).replace(".",",")
        txt(886,54,temperature,22,MINT,true)
        right(1234,53,pressure,18,WHITE,true)
        txt(886,91,label,15,GRAY)
        right(1234,91,sample_label(),15,GRAY,false,206)
    for i in m.states.size():
        var p: float=m.states[i].pressure
        var label: String="1 атм" if absf(p-.101325)<.00001 else ("%.0f МПа"%p if p>=1. else "%.2f"%p)
        if m.states[i].role!="":
            label={"A":"Яч. A","B":"Яч. B","EOS_T":"NIST T","EOS_S":"Звук"}[m.states[i].role]
        keycap(PICKS[i],label,m.index==i,false,true,14)
    txt(886,188,"%.1f кг/м³"%m.medium.density,16,WHITE,true)
    txt(1009,188,"%.1f МПа"%m.medium.bulk,16,WHITE,true)
    right(1234,188,"%.0f м/с"%m.medium.speed,16,WHITE,true)
    txt(886,210,"Плотность",13,GRAY)
    txt(1009,210,"Модуль K" if not m.medium.role else ("Модуль Kₛ" if m.medium.role=="EOS_S" else "Модуль Kₜ"),13,GRAY)
    right(1234,210,"Скорость" if not m.medium.role else ("Звук" if m.medium.role=="EOS_S" else "Модель сжатия"),13,GRAY)
    draw_line(Vector2(886,231),Vector2(1234,231),LINE,1.)

func draw_sensor(i: int):
    var center:=display_position(m.BEACONS[i])
    var tone: Color=TINTS[i]
    var active: bool=m.listening and m.channel==i
    var hot := pointer.distance_to(center)<25
    if active or hot or (not m.listening and not m.revealed and m.next_channel()==i):
        var a:=.5+.5*sin(clock*4.)
        draw_circle(center,23.+4.*a,Color(tone,.14),true,-1,true)
        ring(center,23.+4.*a,Color(tone,.65),1.)
    draw_circle(center,15.6,NIGHT,true,-1,true)
    ring(center,15.6,tone,2.0)
    txt(center.x-15,center.y+6,["A","B","C"][i],17,tone,true,30,HORIZONTAL_ALIGNMENT_CENTER)

func draw_trace(i: int):
    var r:Rect2=SIGNALS[i]
    var color: Color=TINTS[i]
    var x:=r.position.x
    var y:=r.position.y
    var active: bool = m.channel==i and m.listening
    var line: PackedFloat32Array=m.traces[i]
    var hot: bool = r.has_point(pointer)
    tile(r,LINE if hot and not m.listening else INK,9,color if hot or active else LINE)
    txt(x+14,y+24,["A","B","C"][i],17,color,true)
    if m.peaks[i]>0.:
        txt(x+42,y+24,"%.3f мкс" % m.peaks[i],15,WHITE)
        right(1219,y+24,"%.2f мм" % (m.ranges[i]*m.DX),16,color,true)
    elif active:
        txt(x+42,y+24,"Измерение…",15,color)
    else:
        txt(x+42,y+24,"Запустить импульс" if m.next_channel()==i else "Нет сигнала",15,GRAY)
    var y0:=y+65
    draw_line(Vector2(x+15,y0),Vector2(x+333,y0),Color(GRAY,.42),1.)
    for j in 5:
        var a:=x+15.+(318./4.)*j
        draw_line(Vector2(a,y+38),Vector2(a,y+92),Color(LINE,.86),1.)
    if line.size()>1:
        var span:=45.
        for value in line:
            span=maxf(span,absf(value))
        var vertices:=PackedVector2Array()
        vertices.resize(line.size())
        for j in line.size():
            vertices[j]=Vector2(x+15.+318.*(j+1)/m.SAMPLES,y0-25.*line[j]/span)
        draw_polyline(vertices,color,1.7,true)
        if m.peaks[i]>0.:
            var peak: int=roundi(m.peaks[i]/m.dt_us)-1
            if peak<line.size():
                var p:=vertices[peak]
                draw_line(Vector2(p.x,y+36),Vector2(p.x,y+93),Color(color,.52),1.7)
                draw_circle(p,3.8,WHITE,true,-1,true)
        if active:
            var now: float=x+15.+318.*m.timer/m.SAMPLES
            draw_line(Vector2(now,y+35),Vector2(now,y+95),WHITE,1.5)

func draw_hunt():
    for i in 3:
        draw_sensor(i)
        draw_trace(i)
    var ready: bool=m.next_channel()<0
    var title: String="Найдите отражатель"
    var help: String="Измерьте эхо из трёх точек."
    var action: String="Импульс   ·   "+["A","B","C"][maxi(m.next_channel(),0)]
    if m.revealed:
        title="Цель найдена"
        var err: float=m.guess.distance_to(m.hidden)*m.DX
        help="До центра   %.2f мм" % err
        action="Следующая цель   →"
        var c:=display_position(m.hidden)
        ring(c,m.RADIUS*4.,WHITE,1.7)
        var a:=display_position(m.guess)
        draw_circle(a,4.,GOLD,true,-1,true)
        var found:=display_position(m.estimate)
        draw_line(found-Vector2(8,0),found+Vector2(8,0),WHITE,1.8)
        draw_line(found-Vector2(0,8),found+Vector2(0,8),WHITE,1.8)
    elif ready:
        title="Отметьте центр"
        help="Нажмите в точке пересечения дуг."
        action="Измерить заново"
        if m.guess!=m.NEG:
            var miss:=display_position(m.guess)
            ring(miss,9.,RED,2.)
            draw_circle(miss,2.,RED)
            help="Мимо. Попробуйте ближе к дугам."
        if AREA.has_point(pointer):
            ring(pointer,32.,Color(WHITE,.65),1.6)
            draw_circle(pointer,2.4,WHITE,true,-1,true)
    elif m.listening:
        help="Вычитаем сигнал без препятствия."
        action="Пауза" if not m.paused else "Продолжить"
    txt(886,271,title,24,WHITE,true)
    txt(886,302,help,16,GRAY)
    keycap(MAIN,action,false,true,true,18)
    txt(886,762,"Время эха   ·   расстояние до центра",14,GRAY)
    if status!="":
        txt(48,730,status,16,MINT,true)
    elif m.revealed:
        txt(48,719,"Теперь видно отражение от стенки диска.",17,WHITE,true)
        txt(48,746,"Нажмите A, B или C для повтора с другого датчика.",15,GRAY)
    elif ready:
        txt(48,719,"Три расстояния до одного центра",17,WHITE,true)
        txt(48,746,"Радиус диска  0,8 мм     ·     Расстояние  =  c × t / 2 + радиус",15,GRAY)
    else:
        txt(48,719,"Нажмите датчик на поле или пробел.",17,WHITE,true)
        txt(48,746,"Дуга появится после записи эха. Найдите общий центр.",15,GRAY)
    keycap(CSV,"Сигналы  ↓",false,false,ready)

func draw_lab():
    txt(886,271,"Волновое поле",24,WHITE,true)
    txt(886,302,"Меняйте форму препятствий",16,GRAY)
    txt(886,324,"и наблюдайте отражение.",16,GRAY)
    for i in 3:
        keycap(TOOLS[i],["Импульс","Стенка","Ластик"][i],brush==i,false,true,15)
    var tips: Array=[["Нажмите в любом месте образца.","Волны можно накладывать."],["Проведите мышью по полю.","Стенка отражает волну."],["Сотрите часть стенки.","Оставьте зазор для дифракции."]]
    txt(886,449,tips[brush][0],16,WHITE)
    txt(886,473,tips[brush][1],16,WHITE)
    draw_line(Vector2(886,503),Vector2(1234,503),LINE)
    for i in 4:
        var label: String=["Область","Шаг сетки","Амплитуда","Срез времени"][i]
        var value: String=["19,2 × 12,8 мм","0,1 мм","5 кПа","%.4f мкс"%m.dt_us][i]
        txt(886,535+32*i,label,16,GRAY)
        right(1234,535+32*i,value,16,WHITE,true)
    keycap(MAIN,"Двойная щель",false,true,true,18)
    txt(886,762,"Модель объёмного сжатия без сдвига",14,GRAY)
    keycap(PAUSE,"Пуск" if m.paused else "Пауза")
    txt(184,731,"Пробел    ·    1–3   инструмент    ·    R   сброс",15,GRAY)
    keycap(RESET,"Очистить")
    if AREA.has_point(pointer):
        ring(pointer,16.,[MINT,BLUE,GOLD][brush],1.6)

func _draw():
    if not m or m.info.is_empty():
        return
    draw_header()
    if m.sandbox:
        draw_lab()
    else:
        draw_hunt()
