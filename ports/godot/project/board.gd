extends Control

const CENTER := Vector2(394, 411)
const SIDE := 624.0
const WHITE := Color("f1f5ff")
const GRAY := Color("8ba3c1")
const LINE := Color("23384c")
const GOLD := Color("ffb756")
const MINT := Color("51e6ce")
const BLUE := Color("7d9eff")
const INK := Color("0d1928")
const NIGHT := Color("081422")
const RED := Color("ff866b")
const ACTION := Color("18453f")
const LABELS := ["Кристалл", "Капля", "Облако"]
const TARGETS := ["Доставьте кристалл", "Расплавьте образец", "Рассеяйте облако"]
const HINTS := [
    ["Нажмите в центр золотого кольца.", "Сохраняйте кристаллический порядок."],
    ["Выберите 76 K и перенесите каплю", "в бирюзовое кольцо."],
    ["Выберите 260 K и верните центр масс", "в синее кольцо. Дождитесь испарения."]
]

var match_state
var pointer = Vector2(-1, -1)
var flash := 0.0
var clock := 0.0
var trail := PackedVector2Array()
var arena := Rect2(CENTER - .5*SIDE*Vector2.ONE, SIDE*Vector2.ONE)
var selectors := [Rect2(802, 535, 126, 62), Rect2(938, 535, 126, 62), Rect2(1074, 535, 126, 62)]
var toggle := Rect2(802, 660, 213, 53)
var spectrum := Rect2(342,32,109,42)
var echo_button := Rect2(457,32,52,42)
var impulse_button := Rect2(515,32,93,42)
var layers_button := Rect2(614,32,99,42)
var show_layers := false
var export_button := Rect2(360,735,171,39)
var status := ""
var again := Rect2(1027, 660, 173, 53)
var font: Font
var bold: FontVariation

func _ready():
    font = ThemeDB.fallback_font
    bold = FontVariation.new()
    bold.base_font = font
    bold.variation_embolden = .64

static func map_to_screen(pos: Vector2) -> Vector2:
    return CENTER + SIDE*Vector2(pos.x, -pos.y)

static func from_screen(pos: Vector2) -> Vector2:
    return (pos-CENTER) * Vector2(1.0,-1.0) / SIDE

func txt(x: float, y: float, label: String, px: int, color: Color, heavy := false, w := -1, align := HORIZONTAL_ALIGNMENT_LEFT):
    draw_string(bold if heavy else font, Vector2(x, y), label, align, w, px, color)

func right(x: float,y: float, label: String, px: int, color: Color, heavy := false, width := 190):
    txt(x-width,y,label,px,color,heavy,width,HORIZONTAL_ALIGNMENT_RIGHT)

func tile(rect: Rect2, color: Color, radius: int, edge := Color.TRANSPARENT):
    var style := StyleBoxFlat.new()
    style.bg_color = color
    style.set_corner_radius_all(radius)
    if edge.a > 0.0:
        style.set_border_width_all(1)
        style.border_color = edge
    draw_style_box(style, rect)

func ring(center: Vector2, radius: float, col: Color, width := 1.0, fraction := 1.0):
    draw_arc(center, radius, -PI*.5, -PI*.5+TAU*fraction, 92, col, width, true)

func _draw():
    if not match_state or match_state.state.is_empty():
        return
    var g = match_state
    var data: Dictionary = g.state
    var theme: Color = [GOLD, MINT, BLUE][g.goal]
    var center := map_to_screen(g.center())
    var target := map_to_screen(g.GATES[g.goal])
    var dest := map_to_screen(g.aim)
    var pulse := .5 + .5*sin(clock*3.4)
    var zone: float = SIDE*g.RADIUS
    var locked: bool = g.in_gate() and g.structure_ok()
    var progress := clampf(float(g.held)/g.HOLD, 0, 1)
    var count: int = data.count
    var fraction := float(data.ordered)/count
    var density := float(data.dense)/count
    var unit := arena.size.x / 16.0
    var l := arena.position
    # Target grid and edge marks take the place of an opaque floor so the
    # physical 3D sample remains visible at any position in the chamber.
    for i in range(1,16):
        for j in range(1,16):
            var p := l+Vector2(i,j)*unit
            if center.distance_to(p) > 168.0 or density < .15:
                draw_circle(p,1.13,Color(GRAY,.28),true,-1,true)
    tile(arena,Color.TRANSPARENT,13,LINE)
    for i in range(4):
        var corner := l+Vector2(i%2,i/2)*SIDE
        var dir := (CENTER-corner).sign()
        draw_line(corner+Vector2(0,dir.y*15),corner+Vector2(0,dir.y*42),GRAY,2)
        draw_line(corner+Vector2(dir.x*15,0),corner+Vector2(dir.x*42,0),GRAY,2)
    for i in range(1,16):
        var tick := 11.0 if i%4==0 else 5.0
        for sign_y in [-1,1]:
            var mark := Vector2(l.x+i*unit,CENTER.y+sign_y*SIDE*.5)
            draw_line(mark,mark-Vector2(0,sign_y*tick),LINE,1.6)
            mark=Vector2(CENTER.x+sign_y*SIDE*.5, l.y+i*unit)
            draw_line(mark,mark-Vector2(sign_y*tick,0),LINE,1.6)
    if trail.size()>1 and not g.won:
        for i in range(1,trail.size()):
            draw_line(trail[i-1],trail[i],Color(MINT,.52*i/trail.size()),2,true)
    if not g.won:
        if center.distance_to(dest)>24:
            draw_dashed_line(center,dest,Color(WHITE,.7),1.25,8,true,true)
            ring(dest,7,WHITE,1.5)
            draw_circle(dest,2,WHITE)
        draw_circle(target,zone+6*pulse,Color(theme,.10),true,-1,true)
        ring(target,zone+8+7*pulse,Color(theme,.26-.14*pulse),1.6)
        ring(target,zone,Color(NIGHT,.76),6)
        ring(target,zone,theme,2.4)
        ring(target,zone+4,WHITE,3,progress)
        for i in 4:
            var direction := Vector2.from_angle(PI*.5*i)
            draw_line(target+direction*(zone-6),target+direction*(zone+6),theme,2.5,true)
        if center.distance_to(target)>60:
            txt(target.x-42,target.y+6,"0%d" % (g.goal+1),17,theme,true,84,HORIZONTAL_ALIGNMENT_CENTER)
        ring(center,10,NIGHT,5)
        ring(center,10,WHITE,2)
        draw_circle(center,3,WHITE)
        if flash > 0:
            ring(center,50+109*(1-flash),Color(MINT,flash*.8),3)
    # Brand and compact simulation readout.
    draw_line(Vector2(752,48),Vector2(752,752),LINE,1.1)
    var logo := Vector2(100,53)
    for i in 3:
        var a := Vector2.from_angle(TAU*i/3.-PI*.5)
        draw_circle(logo+a*9.4,6.6,[GOLD,MINT,BLUE][i],true,-1,true)
    txt(130,62,"AXIOM",23,WHITE,true)
    txt(228,60,"/  ПЕРЕНОС",16,GRAY)
    var tabs := [spectrum,echo_button,impulse_button,layers_button]
    for j in (4 if show_layers else 3):
        var rect: Rect2 = tabs[j]
        tile(rect,LINE if rect.has_point(pointer) else INK,9,LINE)
        txt(rect.position.x,59,["Дифракция","Эхо","Импульс","Сдвиг 3D"][j],
            16,MINT,true,rect.size.x,HORIZONTAL_ALIGNMENT_CENTER)
    txt(82,762,"Мышь или WASD   ·   движение",15,GRAY)
    tile(export_button,LINE if export_button.has_point(pointer) else INK,8,LINE)
    txt(360,760,"Запись   ·   Ctrl+S",15,WHITE,true,171,HORIZONTAL_ALIGNMENT_CENTER)
    right(706,762,"%.2f пс" % g.time_ps,17,WHITE,true)
    # Instrument strip and task progression.
    for i in 3:
        var hot: bool = i==g.goal
        var color: Color = MINT if i<g.goal or g.won else (theme if hot else LINE.lightened(.11))
        var x := 802+i*136
        tile(Rect2(x,55,126,5),color,2)
        txt(x,93,"0%d    " % (i+1) + LABELS[i],15,color if i<=g.goal else GRAY,hot)
    txt(802,163,TARGETS[g.goal] if not g.won else "Маршрут пройден",30,WHITE,true)
    if g.won:
        txt(802,203,"Все три состояния получены.",17,GRAY)
        txt(802,229,"%d атомов на старте и на финише." % count,17,GRAY)
    else:
        txt(802,203,HINTS[g.goal][0],17,GRAY)
        txt(802,229,HINTS[g.goal][1],17,GRAY)
    tile(Rect2(802,263,398,80),INK,12,LINE)
    var condition: String
    match g.goal:
        0: condition = "Порядок ≥ 97   ·   группа ≥ 162"
        1: condition = "Порядок ≤ 21   ·   группа ≥ 115"
        _: condition = "Плотных частиц ≤ 18"
    txt(817,291,condition,15,WHITE)
    right(1181,291,"%.0f %%" % (progress*100),16,theme,true,74)
    tile(Rect2(818,310,365,8),LINE,4)
    if progress>.01:
        tile(Rect2(818,310,maxf(8,365*progress),8),theme,4)
    txt(802,381,"С порядком",15,GRAY)
    right(1200,381,str(data.ordered),17,GOLD,true)
    txt(802,412,"В крупнейшей группе",15,GRAY)
    right(1200,412,str(data.largest),17,MINT,true)
    txt(802,443,"Плотных частиц",15,GRAY)
    right(1200,443,str(data.dense),17,WHITE,true)
    draw_line(Vector2(802,461),Vector2(1200,461),LINE)
    txt(802,504,"Термостат",18,WHITE,true)
    right(1200,505,"%.1f K" % data.temperature,24,WHITE,true)
    for i in 3:
        var selected: bool = i==g.control
        var rect: Rect2 = selectors[i]
        var col: Color = [BLUE,MINT,RED][i]
        var fill := Color(col,.17) if selected else INK
        if rect.has_point(pointer):
            fill = fill.lightened(.095)
        tile(rect,fill,10,col if selected else LINE)
        txt(rect.position.x+13,rect.position.y+37,str(i+1),13,col if selected else GRAY,true)
        txt(rect.position.x+37,rect.position.y+39,"%d K" % int(g.TEMPS[i]),19,col if selected else WHITE,true)
    var feedback: String = "Центр масс вне кольца"
    if g.in_gate():
        feedback = "Удерживайте положение" if locked else "Измените температуру"
    if g.won:
        feedback = "Задание выполнено"
    if g.paused and not g.won:
        feedback = "Нажмите на поле для старта" if g.ticks == 0 else "Пауза"
    if not status.is_empty():
        feedback = status
    if not g.failure.is_empty():
        feedback = g.failure
    draw_circle(Vector2(808,627),4,theme)
    txt(823,633,feedback,15,theme)
    tile(toggle,MINT.lightened(.1) if toggle.has_point(pointer) else MINT,11)
    tile(again,LINE if again.has_point(pointer) else INK,11,LINE)
    var toggle_text := "Новая игра" if g.won else ("Пуск" if g.paused else "Пауза")
    txt(802,693,toggle_text,18,NIGHT,true,213,HORIZONTAL_ALIGNMENT_CENTER)
    txt(1027,693,"К последней цели" if g.won else "Повтор этапа",17,WHITE,true,173,HORIZONTAL_ALIGNMENT_CENTER)
    txt(802,760,"Пробел   ·   пауза       R   ·   повтор этапа",15,GRAY)
    if g.won:
        tile(Rect2(CENTER-Vector2(196,77),Vector2(392,154)),Color(.03,.07,.11,.96),18,Color(MINT,.66))
        txt(CENTER.x-190,CENTER.y-15,"3 из 3",30,MINT,true,380,HORIZONTAL_ALIGNMENT_CENTER)
        txt(CENTER.x-190,CENTER.y+32,"Время   ·   %.2f пс" % g.time_ps,21,WHITE,true,380,HORIZONTAL_ALIGNMENT_CENTER)
