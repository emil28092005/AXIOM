extends "res://board.gd"

const SCAN := Rect2(802,213,398,199)
const RETURN := Rect2(369,32,158,42)
const IMPORT := Rect2(82,739,114,40)
const RELAX := Rect2(204,739,133,40)
const COMPRESS := Rect2(345,739,145,40)
const HEAT := Rect2(498,739,77,40)
const SAVE := Rect2(583,739,123,40)
const RESET := Rect2(802,665,189,49)
const AGAIN := Rect2(1002,665,198,49)
const NAMES := ["01   Поиск", "02   Поворот", "03   Максимум"]
const ACCENTS := [MINT, GOLD, BLUE]
var m
var texture: ImageTexture
var busy := false
var progress := 0.
var operation := ""

func calibrate():
    if m == null or m.intensity.size() != m.W*m.H:
        return
    var im := Image.create(m.W,m.H,false,Image.FORMAT_RGBA8)
    for i in m.intensity.size():
        var v := clampf(m.intensity[i]/m.best,0.,1.)
        var color := Color("0d192f").lerp(Color("264e8a"),clampf(4.0*v,0.,1.))
        color = color.lerp(MINT,smoothstep(.15,.55,v))
        color = color.lerp(GOLD,smoothstep(.55,.89,v))
        color = color.lerp(WHITE,smoothstep(.92,1.,v))
        im.set_pixel(i%m.W,floori(i/float(m.W)),color)
    texture = ImageTexture.create_from_image(im)

func action(r: Rect2, title: String, primary := false, available := true):
    var hot := r.has_point(pointer) and available
    var bg := MINT if primary else INK
    if not available:
        bg = INK
    tile(r,bg.lightened(.09) if hot else bg,9,LINE if not primary else Color.TRANSPARENT)
    var color := (NIGHT if primary else WHITE) if available else GRAY
    txt(r.position.x,r.get_center().y+6.,title,16,color,true,int(r.size.x),HORIZONTAL_ALIGNMENT_CENTER)

func _draw():
    if not m or m.state.is_empty():
        return
    var accent: Color = ACCENTS[m.channel]
    var g: Dictionary = m.state
    var cx := CENTER + Vector2(0,-12)
    var locked: bool = m.signal_now >= m.best*m.THRESHOLD
    var degrees := Vector2((m.aim.x-.5)*360,(.5-m.aim.y)*180)
    draw_line(Vector2(752,48),Vector2(752,752),LINE,1.1)
    var logo := Vector2(100,53)
    for i in 3:
        var a := Vector2.from_angle(TAU*i/3.-PI*.5)
        draw_circle(logo+a*9.4,6.6,[GOLD,MINT,BLUE][i],true,-1,true)
    txt(130,62,"AXIOM",23,WHITE,true)
    txt(233,61,"/   ДИФРАКЦИЯ",16,GRAY)
    action(RETURN,"←  Перенос",false,not busy)
    right(706,61,"32 H₂    ·    %.1f K" % g.temperature,16,GRAY)
    ring(cx,279,LINE,1.1)
    ring(cx,289,Color(LINE,.36),1.2)
    for i in 120:
        var unit := Vector2.from_angle(i*TAU/120.)
        var n := 12.0 if i%10==0 else (7. if i%5==0 else 3.)
        draw_line(cx+unit*279,cx+unit*(279+n),GRAY if i%10==0 else LINE,1.2,true)
    var ray := Vector2.from_angle(deg_to_rad(degrees.x)-PI/2.)
    draw_circle(cx+ray*279,5,accent,true,-1,true)
    var phi := deg_to_rad(-degrees.y)
    draw_circle(cx+Vector2.from_angle(phi)*289,4,WHITE,true,-1,true)
    if locked:
        ring(cx,285,accent,2.4,float(m.held)/m.DWELL)
    if flash > 0.:
        ring(cx,230+60*(1.-flash),Color(accent,flash*.7),2.)
    txt(82,116,"АЗИМУТ",13,GRAY,true)
    txt(82,146,"%+.1f°" % degrees.x,21,WHITE,true)
    right(706,116,"НАКЛОН",13,GRAY,true)
    right(706,146,"%+.1f°" % degrees.y,21,WHITE,true)
    txt(82,669,"I {111}",14,GRAY)
    txt(82,699,"%.3f" % g.bragg,21,MINT,true)
    right(706,669,"Порядок Q₆",14,GRAY)
    right(706,699,"%.3f" % g.q6,21,GOLD,true)
    if status:
        tile(Rect2(137,607,514,44),Color(NIGHT,.97),12,LINE)
        txt(137,636,status,16,WHITE,true,514,HORIZONTAL_ALIGNMENT_CENTER)
    txt(240,719,"%.3f см³/моль" % g.molar_volume,15,GRAY,true,308,HORIZONTAL_ALIGNMENT_CENTER)
    action(IMPORT,"Открыть",false,not busy)
    action(RELAX,"12 K  ·  1 атм",false,not busy)
    action(COMPRESS,"12 K  ·  30 МПа",false,not busy)
    action(HEAT,"60 K",false,not busy)
    action(SAVE,"Сохранить",false,not busy)
    for i in 3:
        var x := 802+i*136
        var done: bool = m.complete or m.channel>i
        var col: Color = MINT if done else (accent if m.channel==i else GRAY)
        tile(Rect2(x,55,126,5),col if done or m.channel==i else LINE,2)
        txt(x,93,NAMES[i],15,col,true)
    txt(802,147,"Спектр снят" if m.complete else "Найдите яркий пик",29,WHITE,true)
    txt(802,180,"Три пика измерены на одном образце." if m.complete else "Нажмите на карту и удерживайте сигнал.",16,GRAY)
    if texture:
        draw_texture_rect(texture,SCAN,false)
    for i in range(1,4):
        var x := SCAN.position.x+i*SCAN.size.x/4.
        draw_line(Vector2(x,SCAN.position.y),Vector2(x,SCAN.end.y),Color(WHITE,.09))
    draw_line(Vector2(SCAN.position.x,SCAN.get_center().y),Vector2(SCAN.end.x,SCAN.get_center().y),Color(WHITE,.14))
    draw_rect(SCAN,LINE,false,1.5)
    var aim: Vector2 = SCAN.position+SCAN.size*m.aim
    ring(aim,10,Color(NIGHT,.83),4.)
    ring(aim,10,WHITE,1.65)
    draw_circle(aim,2,WHITE)
    txt(802,439,"−180°",14,GRAY)
    txt(976,439,"0°",14,GRAY,false,50,HORIZONTAL_ALIGNMENT_CENTER)
    right(1200,439,"+180°",14,GRAY)
    var percentage := clampf(m.signal_now/m.best,0,1)*100
    txt(802,481,"Сила сигнала",17,WHITE,true)
    right(1200,481,"%.0f %%" % percentage,21,accent,true)
    tile(Rect2(802,499,398,9),LINE,4)
    if percentage>.6:
        tile(Rect2(802,499,3.98*percentage,9),accent,4)
    var bar: float = 802+398*m.THRESHOLD
    draw_line(Vector2(bar,494),Vector2(bar,513),WHITE,2.)
    txt(802,546,"Интенсивность / N²",16,GRAY)
    right(1200,546,"%.4f" % m.signal_now,16,WHITE,true)
    txt(802,577,"Модуль вектора рассеяния",16,GRAY)
    right(1200,577,"%.3f Å⁻¹" % (TAU*sqrt(m.SHELLS[m.channel])/g.box),16,WHITE,true)
    var hint := "Порог 87 %   ·   выдержка 0,72 с"
    if locked:
        hint = "Пик найден   ·   удерживайте"
    if m.complete:
        hint = "Три измерения готовы"
    if busy:
        hint = "%s   ·   %d %%" % [operation, int(100.*progress)]
    draw_circle(Vector2(809,622),4,accent)
    txt(823,628,hint,15,accent,true)
    action(RESET,"Отменить" if busy else "Вернуть образец")
    action(AGAIN,"Повторить" if m.complete else "Подсказка",true,not busy)
    txt(802,762,"Вращение мышью или стрелками   ·   Tab",15,GRAY)
