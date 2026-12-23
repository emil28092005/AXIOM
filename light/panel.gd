extends "res://ink.gd"

const NAMES=["Левый позже","Одновременно","Правый позже"]
const TIMES=["−0,50 фс","0,00 фс","+0,50 фс"]
const INPUTS=["mirror","symmetric","primary"]
const QUANTUM=["mirror","symmetric","primary"]
const SKY=[Color("79bdff"),Color("75f4d5"),Color("ffb067")]
const LILAC=Color("c7abff")
const FILM=Rect2(265,665,1079,36)
const START=4.6
const END=14.6
const PHASE=["Фотоны","Заряды","Захват","Атомы","Удар","Исход"]
const BREAKS=[0.,1.6,2.55,3.25,START,12.1]
const GOALS=["23","12","free"]
const REQUEST=["Соедини 2 и 3","Соедини 1 и 2","Разведи три атома"]
const BADGES=["H 1","H 2","H 3"]

var base=""
var rec
var cache={}
var waves={}
var shot={}
var source={}
var sky:ShaderMaterial
var slot=2
var chapter=0
var now=0.
var clock=0.
var last=0.
var raw_row
var x=Vector3.ZERO
var radii=Vector3.ZERO
var speed=1.
var playing=false
var dragging=false
var confirmed=false
var fatal=""
var folder=""
var saved=""
var game=false
var level=0
var attempt=0
var waiting=false
var success=false
var picker:FileDialog
var custom=false
var origin=""

func _ready():
    setup()
    Engine.max_fps=24
    var args=OS.get_cmdline_user_args()
    checking="--test" in args
    folder=OS.get_environment("AXIOM_THERMAL_HOME")
    if folder=="":
        folder=OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS)
        if folder=="":folder=OS.get_user_data_dir()
        folder=folder.path_join("AXIOM")
    folder=folder.path_join("Light")
    var path=base.get_base_dir().path_join("triad")
    rec=load(path.path_join("record.gd")).new()
    rec.base=path
    var panel=ColorRect.new()
    panel.mouse_filter=Control.MOUSE_FILTER_IGNORE
    panel.show_behind_parent=true
    panel.size=FULL
    sky=ShaderMaterial.new()
    var shader=Shader.new()
    shader.code=FileAccess.get_file_as_string(base.path_join("filament.gdshader"))
    sky.shader=shader
    panel.material=sky
    add_child(panel)
    get_window().files_dropped.connect(drop)
    var pos=args.find("--file")
    if pos>=0 and pos+1<args.size():
        if not open_file(args[pos+1]):fatal="Проверьте файл AXL или AX3 с источником фотонов."
    elif not choose(2,false):
        fatal="Не удалось открыть опыт.   "+notice
    if fatal!="":
        playing=false
        queue_redraw()
        return
    if "--game" in args:begin_game()
    elif not checking:playing=true

func calculate(path):
    var lines=[]
    var cmd=["-B",base.path_join("experiment.py"),"--engine","rust","--stream","--input",path]
    var code=OS.execute("python3",cmd,lines,true)
    var response="".join(lines).strip_edges()
    if code!=0:
        notify("Не удалось запустить опыт.   "+response.right(122),6.)
        return {}
    var report=JSON.parse_string(response)
    if not report is Dictionary or not report.has("motion"):return {}
    var data=rec.nuclei(Marshalls.base64_to_raw(report.motion))
    if data.is_empty():return {}
    return {"q":data,"events":report.events,"counts":report.ledger,
        "input":Marshalls.base64_to_raw(report.optical)}

func compare_wave(id):
    if waves.has(id):return
    var v=rec.wave(rec.base.path_join("data/cc-pvtz/"+QUANTUM[id]+".axw"))
    if v.is_empty():return
    var f=v.frames[-1]
    waves[id]=Vector3(f[11],f[12],f[13])

func activate(data,id,replay):
    shot=data.q
    source=data
    slot=id
    if id>=0:compare_wave(id)
    confirmed=false
    seek(0.)
    playing=replay

func choose(id,replay=true):
    if id<0 or id>2:return false
    if not cache.has(id):
        var input=base.path_join("data/"+INPUTS[id]+".axl")
        var c=calculate(input)
        if c.is_empty():return false
        cache[id]=c
    custom=false
    origin=base.path_join("data/"+INPUTS[id]+".axl")
    if game:
        waiting=false
        attempt+=1
        success=false
    remaining=0.
    activate(cache[id],id,replay)
    if game:seek(START+.3)
    return true

func open_file(path):
    var data=calculate(path)
    if data.is_empty():return false
    custom=true
    game=false
    waiting=false
    origin=path
    var m=data.q.m
    var id=-1
    if m.energy==1.8 and m.distance==7:
        id=[-.5,0.,.5].find(m.delay)
    activate(data,id,true)
    return true

func begin_game():
    level=0
    attempt=0
    game=true
    choose(1,false)
    attempt=0
    waiting=true
    seek(START)

func lens(u):
    return 720.+531.*u/sqrt(u*u+7.12)

func seek(t):
    now=clampf(t,0.,END)
    chapter=0
    for i in BREAKS.size():
        if now>=BREAKS[i]:chapter=i
    clock=clampf((now-START)*10.,0.,shot.fs)
    var z=clock*10.
    var a=clampi(floori(z),0,shot.count-1)
    var row=rec.row(shot,a)
    if a+1<shot.count:
        var b=rec.row(shot,a+1)
        for k in 9:row[k]=lerpf(row[k],b[k],z-a)
    raw_row=row
    var m=shot.m.result
    confirmed=m.confirmed_fs!=null and clock>=m.confirmed_fs
    var light=Vector3.ZERO
    var tail=Vector3.ZERO
    var intensity=smoothstep(1.21,1.59,now)
    var coast=1.-smoothstep(3.25,START,now)
    var size=lerpf(2.8,35.,smoothstep(1.6,2.92,now))
    for j in 3:
        var d=row[j+3]-row[4]
        var v=row[j+6]-row[7]
        x[j]=lerpf(301.+419.*j,lens(d),1.-coast)
        var from_x=lens(d-v*1.85)
        tail[j]=clampf((from_x-x[j])*smoothstep(START,START+.3,now),-170.,170.)
        light[j]=intensity
    var sep=minf(x.y-x.x,x.z-x.y)
    var radius=minf(size,maxf(4.,.335*sep))
    radii=Vector3(radius,radius,radius)
    if x.y-x.x>2.*size+10.:radii.x=size
    if x.z-x.y>2.*size+10.:radii.z=size
    var gap=minf(row[4]-row[3],row[5]-row[4])
    var flash=exp(-pow((now-1.63)/.145,2.))*.11+exp(-pow((now-2.61)/.14,2.))*.5
    if now>=START:flash+=.7*maxf(0.,1.-gap/.78)
    var bond=Vector2(-1400.,-1100.)
    var power=0.
    if confirmed and m.outcome in ["12","23"]:
        bond=Vector2(x.x,x.y) if m.outcome=="12" else Vector2(x.y,x.z)
        power=smoothstep(m.confirmed_fs,m.confirmed_fs+2.,clock)
    sky.set_shader_parameter("x",x)
    sky.set_shader_parameter("rad",radii)
    sky.set_shader_parameter("weights",light)
    sky.set_shader_parameter("trail",tail)
    sky.set_shader_parameter("phase",now)
    sky.set_shader_parameter("readiness",smoothstep(2.58,3.,now))
    sky.set_shader_parameter("flare",flash)
    sky.set_shader_parameter("bonded",bond)
    sky.set_shader_parameter("glow",power)
    sky.set_shader_parameter("show_axis",smoothstep(3.3,4.7,now))
    if now>=END:
        playing=false
        if game and not waiting:success=m.outcome==GOALS[level]
    queue_redraw()

func drop(paths):
    if not paths.is_empty():open_file(paths[0])

func browse():
    playing=false
    if picker==null:
        picker=FileDialog.new()
        picker.access=FileDialog.ACCESS_FILESYSTEM
        picker.file_mode=FileDialog.FILE_MODE_OPEN_FILE
        picker.add_filter("*.axl,*.json,*.ax3","Фотонный опыт")
        picker.file_selected.connect(open_file)
        add_child(picker)
    picker.popup_centered_ratio(.76)

func save(glb=false):
    playing=false
    var stamp=Time.get_datetime_string_from_system(false,true).replace(":","-")
    var prefix=folder.path_join("Свет "+stamp)
    if DirAccess.make_dir_recursive_absolute(folder)!=OK:
        notify("Не удалось создать каталог опытов.")
        return false
    var out=prefix
    var index=1
    while DirAccess.dir_exists_absolute(out) or FileAccess.file_exists(out):
        out=prefix+" "+str(index)
        index+=1
    var tmp=out+".axl.tmp"
    if FileAccess.file_exists(tmp):return false
    var file=FileAccess.open(tmp,FileAccess.WRITE)
    if not file:
        notify("Не удалось сохранить входной файл.")
        return false
    file.store_buffer(source.input)
    file.close()
    var args=["-B",base.path_join("experiment.py"),"--input",tmp,"--engine","rust",out]
    if glb:args.append("--glb")
    var lines=[]
    var rc=OS.execute("python3",args,lines,true)
    DirAccess.remove_absolute(tmp)
    if rc!=0 or rec.binary(out.path_join("shot.ax3"),4000000)!=shot.raw:
        notify("Не удалось подтвердить повтор опыта. "+"".join(lines).right(107),6.)
        return false
    saved=out
    notify("Сохранено и проверено    "+saved,6.)
    return true

func do_action(key):
    match key:
        "play":
            if game and waiting:
                notify("Сначала выбери, какой атом опоздает.")
                return
            if now>=END:seek(0.)
            playing=not playing
        "game":
            if game:
                game=false
                waiting=false
                choose(2)
            else:begin_game()
        "new":
            if not success:return
            if level<2:
                level+=1
                attempt=0
                waiting=true
                success=false
                playing=false
                seek(START)
            else:
                game=false
                notify("Все три исхода получены. Теперь можно играть свободно.")
        "save":save(true)
        "open":browse()
        "folder":
            if DirAccess.make_dir_recursive_absolute(folder)==OK and not checking:OS.shell_open(folder)
        "science":
            playing=false
            if not FileAccess.file_exists(origin) and not DirAccess.dir_exists_absolute(origin):
                if not save():return
                origin=saved.path_join("incoming.axl")
            var arg=origin
            if not arg.to_lower().ends_with(".axl") and not DirAccess.dir_exists_absolute(arg):
                if not save():return
                arg=saved.path_join("incoming.axl")
            if not checking and OS.create_process(OS.get_environment("AXIOM_THERMAL_OPEN"),["--triad",arg])<=0:
                notify("Не удалось вызвать «Третий атом».")
        "rate":
            speed=2. if speed==1. else (.5 if speed==2. else 1.)
        "repeat":
            if game and waiting:return
            seek(0.)
            playing=true
        "0","1","2":
            if choose(int(key)):
                # After the photon sequence has been seen, changing the
                # delay replays just the collision. R shows the full path.
                seek(START)
        "finish":
            if game and waiting:return
            seek(END)
    queue_redraw()

func scrub():
    if game and waiting:return
    playing=false
    seek((cursor.x-FILM.position.x)/FILM.size.x*END)

func _input(event):
    if event is InputEventKey and event.pressed and event.keycode==KEY_ESCAPE:
        if picker==null or not picker.visible:get_tree().quit()
        return
    if fatal!="" or (picker!=null and picker.visible):return
    if event is InputEventMouseMotion:
        cursor=event.position
        if dragging:scrub()
        queue_redraw()
    elif event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_LEFT:
        cursor=event.position
        dragging=false
        if event.pressed:
            var key=hit(cursor)
            if key=="scrub":
                dragging=true
                scrub()
            else:do_action(key)
    elif event is InputEventKey and event.pressed:
        if event.echo and event.keycode not in [KEY_LEFT,KEY_RIGHT]:return
        match event.keycode:
            KEY_1,KEY_2,KEY_3:do_action(str(event.keycode-KEY_1))
            KEY_SPACE:do_action("play")
            KEY_ENTER,KEY_KP_ENTER:do_action("new" if game and success else "repeat")
            KEY_HOME,KEY_R:do_action("repeat")
            KEY_END:do_action("finish")
            KEY_LEFT,KEY_RIGHT:
                if not (game and waiting):
                    playing=false
                    seek(now+(-1. if event.keycode==KEY_LEFT else 1.)*(.01 if event.shift_pressed else .16))
            KEY_S:do_action("save")
            KEY_T:do_action("science")
            KEY_O:do_action("open")
            KEY_G:do_action("game")

func _process(dt):
    if remaining>0.:
        remaining-=dt
        if remaining<=0.:queue_redraw()
    if playing and fatal=="":seek(now+minf(dt,.12)*speed)

func top():
    for k in 3:
        draw_arc(Vector2(58,47),19.,TAU*k/3.+.13,TAU*(k+1)/3.-.13,26,SKY[k],3.2,true)
    draw_circle(Vector2(58,47),5.,WHITE)
    label(93,55,"AXIOM",23,WHITE,true)
    label(202,53,"/     Из света",18,PALE)
    button(Rect2(719,27,174,40),"Свободный опыт" if game else "Три задания","game","G     Подбери задержку для заданной цели.",game,SEA,16)
    button(Rect2(904,27,123,40),"Открыть","open","O     Условия AXL, JSON или AX3 с фотонами.",false,ICE,16)
    button(Rect2(1038,27,146,40),"Сохранить","save","S     Сохранить повтор, четырёхвекторы и анимацию GLB.",false,ICE,16)
    button(Rect2(1195,27,205,40),"В лабораторию  ↗","science","T     Открыть эту же историю в «Третьем атоме».",false,SKY[0],16)
    draw_line(Vector2(40,91),Vector2(1400,91),Color(BORDER,.64),1.)

func ray(p,direction,opacity,tint,length_px):
    var n=direction.normalized()
    var t=Vector2(-n.y,n.x)
    for i in 26:
        var a=float(i)/26.
        var b=float(i+1)/26.
        var u=p+n*length_px*a+t*(sin(a*19.-now*5.)*a*5.)
        var v=p+n*length_px*b+t*(sin(b*19.-now*5.)*b*5.)
        var strength=opacity*pow(1.-a,1.8)
        draw_line(u,v,Color(tint,strength*.15),11.,true)
        draw_line(u,v,Color(tint,strength*.8),2.1,true)
    for i in range(6,0,-1):draw_circle(p,3.+2.*i,Color(tint,opacity*.095))
    draw_circle(p,3.,Color(WHITE,opacity))

func fire():
    for i in 3:
        var pt=Vector2(x[i],409.)
        var idx=4*i
        for j in 2:
            var evt=source.events[idx+j]
            var tint=SUN if not j else ICE
            var direction=evt.incoming[0]
            var v=Vector2(float(direction[1]),float(direction[2]))
            if v.length()<.1:v=Vector2(.41,.9)
            var axis=v.normalized()
            var t=now-1.58-j*.095
            var r=clampf(-t*92.,0.,159.)
            for signum in [-1.,1.]:
                if t<=0.:
                    var h=axis*signum
                    ray(pt+r*h,h,1.,tint,97.)
                elif now<2.7:
                    var h=Vector2(1.-2.*j,signum)
                    var p=pt+h*56.*sin(PI*clampf(t/(2.61-1.58-j*.095),0.,1.))
                    var text=["p","e⁻"][j] if signum<0. else ["p̄","e⁺"][j]
                    draw_circle(p,20.,Color(BASE,.8))
                    draw_arc(p,20.,0,TAU,40,tint,1.6,true)
                    label(p.x,p.y+5,text,15,tint,true,.5)
        if now>=2.55:
            var v=clampf((now-2.55)/.85,0.,1.)
            var anti=pt+Vector2(0.,v*136.)
            var opacity=1.-smoothstep(3.,3.53,now)
            draw_line(pt,anti,Color(LILAC,.46*opacity),1.5,true)
            draw_circle(anti,19.,Color(LILAC,.49*opacity))
            label(anti.x,anti.y+6,"H̄",16,Color(WHITE,opacity),true,.5)
            var dx=float(source.events[idx+2].direction[0])
            for sgn in [-1.,1.]:
                var n=Vector2(sgn*dx,0.)
                var pos=pt if sgn>0 else anti
                ray(pos+n*205.*v,-n,opacity,SUN,74.)

func names():
    var numbers=[x.x,x.y,x.z]
    for j in 3:
        var where=numbers[j]
        if j==0:where=minf(where,numbers[1]-89.)
        if j==2:where=maxf(where,numbers[1]+89.)
        var pt=Vector2(where,281.)
        draw_line(pt+Vector2(0,22),Vector2(numbers[j],402.-radii[j]),Color(SKY[j],.45),1.,true)
        box(Rect2(pt.x-32.,pt.y-19.,64.,37.),Color(BASE,.8),18,Color(SKY[j],.57))
        label(pt.x,pt.y+6.,BADGES[j],17,SKY[j],true,.5)
    if now<START:return
    for j in 2:
        var delta=raw_row[4+j]-raw_row[3+j]
        var mid=Vector2((x[j]+x[j+1])/2.,528.)
        var bonded=confirmed and shot.m.result.outcome==["12","23"][j]
        var shade=SEA if bonded else DIM
        draw_line(Vector2(x[j]+6.,513.),Vector2(x[j+1]-6.,513.),Color(shade,.46),1.,true)
        for side in [x[j],x[j+1]]:
            draw_line(Vector2(side,506.),Vector2(side,520.),Color(shade,.6),1.2,true)
        label(mid.x,549.,fmt(delta,3)+" Å",18,shade,bonded,.5,maxf(48.,x[j+1]-x[j]))

func story():
    var state=shot.m.result
    var title=["Двенадцать фотонов","Рождение шести пар","Свет уносит энергию","Три атома водорода","Встреча трёх атомов","Встреча трёх атомов"][chapter]
    var line=["Шесть встреч двух фотонов. Энергии и направления заданы во входном файле.",
        "Три протона и три электрона. Столько же античастиц.",
        "Получились три H, три атома антиводорода и шесть фотонов.",
        "Следим за обычным водородом. Антиводород удаляется в противоположную сторону.",
        "Связь определится, когда третий атом окажется вне досягаемости пары.",
        "На этом отрезке связь ещё нельзя подтвердить."][chapter]
    var tone=WHITE
    if confirmed:
        if state.outcome=="free":
            title="Все три атома разлетаются"
            line="Ни одна пара не удержалась. Измени время прихода одного из атомов."
            tone=SUN
        else:
            title="Связь возникла    ·    H₂ + H"
            line="Внутренняя энергия пары "+state.outcome[0]+"–"+state.outcome[1]+" равна "+fmt(state.internal_eV,3)+" эВ. Одинокий атом уносит "+fmt(state.outgoing_eV,3)+" эВ."
            tone=SEA
    if game:
        title=REQUEST[level]
        if waiting:line="Какой атом должен опоздать? Выбери один из трёх вариантов внизу."
        elif now>=END:
            title="Получилось!" if success else "Другой исход"
            line=("Все задания выполнены." if level==2 else "Цель достигнута. Можно перейти к следующей задаче.") if success else "Попробуй другой порядок удара.    "+REQUEST[level]+"."
            tone=SEA if success else SUN
    label(60,163,title,39,tone,true,0.,964.)
    label(62,204,line,18,PALE,false,0.,962.)
    label(1377,137,("ЗАДАНИЕ    "+str(level+1)+" / 3" if game else ("СТОЛКНОВЕНИЕ" if now>=START else "УСЛОВНЫЙ ОПЫТ")),14,DIM,true,1.)
    var report=fmt(float(source.counts.incoming[0])*1.e-9,4)+" ГэВ"
    if chapter>=1:report=["","3 p   +   3 e⁻","3 H   +   3 анти-H","H   +   H   +   H",fmt(clock,1)+" фс",fmt(clock,1)+" фс"][chapter]
    label(1377,179,report,25,WHITE,true,1.,325.)
    var delay=fmt(shot.m.delay,2)+" фс"
    label(1377,206,("Задержка   "+delay if now>=START else "Вещество и антивещество"),15,SKY[0],false,1.)
    if now<3.53:fire()
    if now>=3.35:names()
    if now<3.55:
        label(720,591,"Схема трёх каналов     ·     Условия встреч и рассеяния подобраны заранее",17,PALE,false,.5)
        label(720,621,"Общий заряд, барионное и лептонное числа равны нулю.",15,DIM,false,.5)
    elif confirmed and waves.has(slot):
        var v=waves[slot]
        label(720,595,"Квантовый опыт      ·      Пара 1–2    "+fmt(100.*v.x,2)+" %         Пара 2–3    "+fmt(100.*v.y,2)+" %         Вне каналов    "+fmt(100.*v.z,2)+" %",18,LILAC,true,.5)
        label(720,625,"Отдельный пакет ядер на 88 фс. Та же задержка, старт с 9 Å и разброс 0,31 Å. На сцене показана классическая траектория.",15,DIM,false,.5)
    else:
        var tag="Движение по прямой    ·    "+fmt(shot.m.energy,2)+" эВ на каждый налетающий атом    ·    "+("cc-pVTZ" if shot.m.basis=="cc-pvtz" else "cc-pVDZ")
        label(720,589,tag,17,PALE,false,.5)
        label(720,620,"Расстояния в ангстремах. Масштаб меняется около среднего атома. Свечение условное.",15,DIM,false,.5)

func transport():
    button(Rect2(43,661,124,44),"Пауза" if playing else ("Повтор" if now>=END else "Пуск"),"play","Пробел     Запустить или остановить время.",false,SEA,17,true)
    button(Rect2(177,661,72,44),deg(speed)+"×","rate","Скорость воспроизведения.",false,PALE,16)
    var start=FILM.position.x
    var end=FILM.end.x
    var y=FILM.get_center().y
    var xnow=lerpf(start,end,now/END)
    draw_line(Vector2(start,y),Vector2(end,y),BORDER,3.)
    draw_line(Vector2(start,y),Vector2(xnow,y),SEA,3.)
    for t in [0.,START,END]:
        var k=lerpf(start,end,t/END)
        draw_circle(Vector2(k,y),4.,SEA if now>=t else DIM)
    draw_circle(Vector2(xnow,y),7.,WHITE)
    label(start,714,"12 γ",14,PALE,true)
    label(lerpf(start,end,START/END),714,"Три атома",14,PALE,true,.5)
    label(end,714,"Итог",14,PALE,true,1.)
    area(FILM,"scrub","Перемотка. Слева показана схема рождения частиц. Затем идёт рассчитанная траектория трёх ядер.")
    button(Rect2(1356,661,43,44),"›","finish","End     Сразу показать итог.",false,PALE,25)

func choices():
    label(44,772,"Кто опоздает?",22,WHITE,true)
    label(45,807,"Выбери ход",16,PALE)
    for j in 3:
        var a=Rect2(265.+j*285.,741.,269.,93.)
        var on=slot==j and not (game and waiting)
        var color=SKY[j]
        var hover=a.has_point(cursor)
        box(a,Color(color,.20 if hover else (.12 if on else .037)),12,color if on or hover else BORDER)
        label(a.position.x+22,778,NAMES[j],19,color if on or hover else WHITE,true)
        label(a.position.x+22,809,TIMES[j],17,PALE)
        label(a.end.x-22,809,"[ "+str(j+1)+" ]",15,color,true,1.)
        area(a,str(j),"Задержка меняется сдвигом источника. Направления и энергии всех входящих фотонов прежние.")
    var next=game and success
    button(Rect2(1132,741,266,93),("Готово" if level==2 else "Дальше") if next else "С начала    ↵",
        "new" if next else "repeat","Enter    Следующая задача." if next else "R     Посмотреть весь опыт с фотонов.",false,SEA,19,next)

func _draw():
    buttons.clear()
    hint=""
    over=""
    if fatal!="":
        label(720,450,fatal,24,ERROR,true,.5,1280.)
        return
    top()
    story()
    transport()
    choices()
    foot("1  2  3    порядок удара       ·       Пробел    пауза       ·       ←  →    время       ·       T    лаборатория       ·       R    от фотонов       ·       Esc    выход")
