extends "res://ink.gd"

const Cell=preload("res://cell.gd")
const Worker=preload("res://worker.gd")
const SITES=[Rect2(29,183,674,390),Rect2(737,183,674,390)]
const TINT=[SEA,SUN]
const TAGS=["T14","T15","T16","T17","T18","load"]
const TEMP=[14.,15.,16.,17.,18.,16.]
const BAR=[.007884,.013434,.021548,.032886,.048148,1.]
const NAMES=["14 K","15 K","16 K","17 K","18 K","16 K  ·  1 МПа"]
const CHART=Rect2(96,668,1290,105)
const KEYS=["d","i","p","v","k"]
const LEGEND=["Плотность","Пик 006","Давление","Объём","Энергия"]
const UNIT=["кг/м³","","МПа","Å³","K / kᵦ"]
const PREC=[2,3,2,0,2]
var base:=""
var catalog:=""
var files
var sample
var trial
var study
var cells:Array=[]
var stored:={}
var shown:Array=[]
var seed_index:=1
var grid:=0
var group:=0
var compare:=0
var section:=0
var index:=0
var total:=1
var curve:=0
var yaw:=1.36
var pitch:=.14
var zoom:=1.
var chosen:=-1
var track:=false
var cloud:=false
var rotating:=false
var running:=false
var elapsed:=0.
var drag:=""
var anchor:=Vector2.ZERO
var moved:=false
var fatal:=""
var picker:FileDialog
var other
var other_side:=1
var last_link:Array=[]
var last_scene:=""
var last_medium:=""
var recent:=""

func _ready():
    setup()
    get_tree().auto_accept_quit=false
    get_window().files_dropped.connect(drop_files)
    var args=OS.get_cmdline_user_args()
    checking="--test" in args
    catalog=base.path_join("data")
    var k=args.find("--catalog")
    if k>=0 and k+1<args.size():
        catalog=args[k+1]
    files=load(base.path_join("model.gd"))
    sample=Worker.new()
    sample.initialize()
    trial=load(base.path_join("trial.gd")).new()
    trial.initialize(self)
    study=load(base.path_join("study.gd")).new()
    study.initialize(self)
    for tint in TINT:
        var cell=Cell.new()
        add_child(cell)
        cell.build(tint,1 if "--fast" in args else 2)
        cells.append(cell)
    if not select_group(0):
        fatal="Не удалось загрузить исходный опыт.  "+notice
        return
    k=args.find("--molecule")
    if k>=0 and k+1<args.size():
        chosen=clampi(int(args[k+1])-1,0,95)
        update()
    k=args.find("--file")
    if k>=0 and k+1<args.size():
        open_file(args[k+1])
    elif "--new" in args:
        page(2)
    elif "--table" in args:
        page(1)

func load_run(path:String,cache:=true):
    if cache and stored.has(path):
        return stored[path]
    var rec=files.new()
    if not rec.read_file(path):
        notify(rec.message+"   "+path.get_base_dir().get_file(),5.)
        return null
    if cache:
        if stored.size()>=8:
            stored.erase(stored.keys()[0])
        stored[path]=rec
    return rec

func source_path(k:int,hot:int,rep:int,g:int)->String:
    var name=TAGS[k]+"-"+("hot" if hot else "4K")+"-"+("half" if g else "main")+"-"+str(rep)
    return catalog.path_join(name).path_join("isobar.axn")

func select_group(k:int,rep:=1,g:=0,mode:=0)->bool:
    if k==5:
        g=0
        mode=0
    if mode>0:
        k=2
        g=0
    if not k in [0,2,4]:
        g=0
    rep=clampi(rep,1,3 if g else 4)
    var records=[]
    for arm in 2:
        var condition=k if mode==0 or arm==0 else 5
        var hot=arm if mode==0 else mode-1
        var record=load_run(source_path(condition,hot,rep,g))
        if not record:
            return false
        records.append(record)
    shown=records
    group=k
    seed_index=rep
    grid=g
    compare=mode
    page(0)
    total=maxi(shown[0].frames,shown[1].frames)-1
    index=total
    cloud=false
    update()
    return true

func page(n:int):
    section=n
    drag=""
    running=false
    rotating=false
    queue_redraw()

func present(rec,arm:int,follow:=false):
    other=rec
    recent=other.file.get_base_dir()
    other_side=arm
    shown[arm]=rec
    total=maxi(shown[0].frames,shown[1].frames)-1
    if follow:
        index=total
    index=clampi(index,0,total)
    cloud=false
    update()

func number(rec)->int:
    return roundi(index*(rec.frames-1.)/maxi(total,1))

func update():
    if shown.size()!=2:return
    for i in 2:
        var rec=shown[i]
        var j=number(rec)
        rec.frame(j)
        cells[i].update(rec,j,2 if cloud else 0,1,chosen)
        cells[i].orient(yaw,pitch,zoom,track)
    queue_redraw()

func seek(to:int):
    trial.follow=false
    index=clampi(to,0,total)
    if index<total:cloud=false
    update()

func home():
    yaw=1.36
    pitch=.14
    zoom=1.
    track=false
    rotating=false
    update()

func header():
    draw_line(Vector2(0,66),Vector2(FULL.x,66),BORDER,1.)
    for k in [2,1,0]:
        var v=Vector2(43,26+k*6)
        draw_colored_polygon(PackedVector2Array([v+Vector2(-17,0),v+Vector2(0,-8),v+Vector2(17,0),v+Vector2(0,8)]),[SEA,SUN,ICE][k])
    label(74,41,"AXIOM",23,WHITE,true)
    label(177,41,"/",21,DIM)
    label(204,41,"Давление",22,PALE,true)
    button(Rect2(352,14,146,38),"Две ячейки","page0","Сравнить два расчёта в одном масштабе.",section==0,SEA,16)
    button(Rect2(508,14,165,38),"Сводка серии","page1","Сравнить усреднённую плотность с уравнением состояния.",section==1,SEA,16)
    if trial.busy():
        button(Rect2(724,14,163,38),"К расчёту","follow","Следить за изменением объёма.",true,ICE)
        button(Rect2(898,14,162,38),"Отложить","halt","Записать состояние для продолжения.",false,SUN)
    elif other and not other.final:
        button(Rect2(690,14,139,38),"Продолжить","resume","Продолжить прерванный опыт в новой папке.",true,ICE)
    elif other:
        button(Rect2(690,14,139,38),"Свой опыт","mine","Вернуть загруженную запись.",other in shown,ICE)
    if not trial.busy():
        button(Rect2(839,14,127,38),"В «Эхо»   ↗","echo" if both_ready() else "","Перенести характеристики обеих сред в игру. A слева, B справа. Клавиша E.",false,SUN,15)
        var can_open=DirAccess.dir_exists_absolute(sample.destination) or recent!=""
        button(Rect2(976,14,86,38),"Папка","folder" if can_open else "","Каталог последнего опыта, среды AXV или сцены GLB.",false,ICE,14)
    button(Rect2(1072,14,135,38),"Открыть…","open" if not trial.busy() else "","Выберите AXN или исходный AXP. Клавиша O.")
    button(Rect2(1217,14,199,38),"+   Новый опыт","new" if not trial.busy() else "","Настроить свой расчёт. Клавиша N.",section==2,SEA,16,true)

func cube(cell,top:Vector2):
    if zoom>1.17 or track:return
    var corners=cell.edges()
    var bounds=Rect2(Vector2.ZERO,Cell.VIEW)
    for j in 8:
        for bit in [1,2,4]:
            if (j&bit)==0 and bounds.has_point(corners[j]) and bounds.has_point(corners[j+bit]):
                draw_line(top+corners[j],top+corners[j+bit],Color(.39,.60,.77,.44),1.25,true)

func pane(i:int):
    var rect=SITES[i]
    var x=rect.position.x-5
    var tint=TINT[i]
    var rec=shown[i]
    var row=rec.trace[number(rec)]
    var cell=cells[i]
    box(Rect2(x,132,684,463),PAPER,14,BORDER)
    var start="из 60 K" if rec.hot else "из 4,2 K"
    label(x+20,169,deg(rec.temperature)+" K",25,tint,true)
    label(x+105,168,fmt(rec.pressure*1000.,3)+" кПа",18,WHITE,true)
    label(x+269,168,start,17,PALE)
    var title="Свой" if rec==other else "Повтор "+str(seed_index)
    label(x+662,168,title+"    ·    "+str(rec.beads)+" срезов",15,DIM,false,1.)
    draw_line(Vector2(x+20,185),Vector2(x+664,185),BORDER,1.)
    cube(cell,rect.position)
    draw_texture_rect(cell.get_texture(),rect,false)
    if zoom<=1.05 and not track:
        label(x+20,226,"кг/м³",15,DIM)
        label(x+20,259,fmt(row.d,2),26,tint,true)
        label(x+20,303,"Объём, Å³",15,DIM)
        label(x+20,332,fmt(row.v,0),21,WHITE,true)
        label(x+20,376,"Пик 006",15,DIM)
        label(x+20,403,fmt(row.i,3),20,PALE,true)
        var k=Vector2(x+609,501)
        var r=3.*Cell.VIEW.y/cell.camera.size
        draw_line(k,k+Vector2(r,0),PALE,2.)
        for off in [0.,r]:
            draw_line(k+Vector2(off,-3),k+Vector2(off,3),PALE,1.7)
        label(k.x+r*.5,k.y-10,"3 Å",14,PALE,false,.5)
    if chosen>=0:
        var center=cell.project(cell.centers[chosen])+rect.position
        var radius=maxf(12.,cell.picking_radius*Cell.VIEW.y/cell.camera.size*1.35)
        if rect.grow(-radius-2).has_point(center):
            draw_arc(center,radius,0,TAU,56,WHITE,1.7,true)
    var where="Проход   "+str(row.at)+" / "+str(rec.steps)
    label(x+20,570,where,15,PALE)
    var status="Подготовка" if row.at<=rec.warm else "Измерения"
    if chosen>=0:status="H₂    № "+str(chosen+1)
    label(x+323,570,status,16,tint,true,.5)
    button(Rect2(x+415,546,78,35),"GLB","scene"+str(i) if rec.final else "","Экспортировать итоговые центроиды в 3D с номерами частиц.",false,ICE,15)
    button(Rect2(x+505,546,159,35),"Толкнуть H₂   ↗","pulse"+str(i) if rec.final else "","Открыть конечные пути в «Отклике» и выбрать эту молекулу.",false,tint,15)
    area(Rect2(rect.position,Vector2(674,357)),"orbit"+str(i),"Мышь вращает обе ячейки. Щелчок отметит молекулу в обоих опытах.")

func _draw():
    begin_page()
    if fatal!="":
        label(720,455,fatal,21,ERROR,true,.5,1300.)
        return
    header()
    if section==1:
        study.draw(self)
        return
    if section==2:
        trial.draw(self)
        return
    label(24,105,"Серия",16,PALE,true)
    var x=102.
    for j in 6:
        var w=86 if j<5 else 164
        button(Rect2(x,80,w,36),NAMES[j],"pair"+str(j),"Сравнить два старта при одинаковом давлении.",group==j and compare==0 and not other in shown,ICE,16)
        x+=w+9
    button(Rect2(777,80,164,36),"Два давления","compression","Два давления при 16 K. Начальный образец общий, зёрна разные.",compare>0,SUN)
    button(Rect2(950,80,134,36),"Из 60 K" if compare==2 else "Из 4,2 K","swap" if compare else "","Сменить начало обеих веток сжатия.",compare>0,SUN)
    if other in shown:
        label(1253,104,"Заданы свои условия",16,PALE,false,.5)
    else:
        page_buttons()
    for i in 2:pane(i)
    plot()
    controls()
    foot("Пробел   повтор      ← →   кадр      C   облако      F   следить      H   вид      E   эхо      Tab   сводка")

func page_buttons():
    button(Rect2(1100,80,119,36),"Сетка "+str(64 if grid else 128),"grid" if (group in [0,2,4] and not compare and not other in shown) else "","Переключить число срезов для 14, 16 или 18 K.",grid==1,ICE)
    button(Rect2(1230,80,38,36),"−","prev","Предыдущая пара из серии.")
    label(1320,104,"Пара "+str(seed_index),16,PALE,true,.5)
    button(Rect2(1378,80,38,36),"+","next","Следующая пара из серии.")


func plot():
    box(Rect2(24,609,1392,196),PAPER,14,BORDER)
    var key=KEYS[curve]
    var unit=UNIT[curve]
    var suffix=" "+unit if unit else ""
    var x=43
    for i in 5:
        var w=[125,97,128,100,104][i]
        button(Rect2(x,621,w,32),LEGEND[i],"plot"+str(i),["Масса 96 H₂ на объём текущей ячейки. Итог справа использует средний объём.","Дифракция вдоль оси Z, интенсивность 006 усреднена по срезам.","По виртуальному изменению объёма. Первые кадры подготовки могут выходить за шкалу.","Объём периодической ячейки в кубических ангстремах.","Поступательная кинетическая энергия одной молекулы, делённая на kᵦ."][i],i==curve,ICE,15)
        x+=w+7
    label(655,643,"Масса / средний объём" if curve==0 else "По измерениям",15,PALE)
    var low=INF
    var high=-INF
    var cut=false
    for i in 2:
        var rec=shown[i]
        var s=fmt(rec.means.get(key),PREC[curve])
        label(1083+i*293,644,s+suffix,18,TINT[i],true,1.)
        for r in rec.trace:
            if key=="p" and r.at<rec.warm and absf(r.p)>20.:
                cut=true
                continue
            low=minf(low,r[key])
            high=maxf(high,r[key])
    if not is_finite(low) or not is_finite(high):
        low=-10.
        high=10.
    var dy=maxf(.01,(high-low)*.076)
    low-=dy
    high+=dy
    if curve==1:
        low=0.
        high=minf(1.,high)
    if curve==2:
        low=minf(low,-5.)
        high=maxf(high,5.)
    var first=shown[0]
    var shared=first.done==shown[1].done and first.warm==shown[1].warm and first.done>0
    var left=CHART.position.x
    var right=CHART.end.x
    var span=CHART.size.x
    if shared:
        var fraction=clampf(float(first.warm)/first.done,0.,1.)
        box(Rect2(CHART.position,Vector2(span*fraction,CHART.size.y)),Color(ICE,.047),0)
        if fraction<1.:
            var split=left+span*fraction
            draw_dashed_line(Vector2(split,CHART.position.y),Vector2(split,CHART.end.y),PALE,1.,4.)
            if fraction>.17 and fraction<.82:
                label(split,794,"После "+str(first.warm)+"   /   измерения",13,DIM,false,.5)
    for i in 3:
        var y=CHART.position.y+i*CHART.size.y*.5
        var decimals=2 if curve==1 else 0
        label(left-12,y+5,fmt(lerpf(high,low,.5*i),decimals),14,PALE,false,1.,56.)
        draw_line(Vector2(left,y),Vector2(right,y),BORDER,1.)
    var meter="Проходы выборки" if shared else "Доля записи"
    if cut:meter+="     ·     крайние значения обрезаны"
    label(left,794,"0",13,DIM)
    label(left+.72*span,794,meter,13,DIM,false,.5)
    label(right,794,str(first.done) if shared else "100 %",13,DIM,false,1.)
    var pos=left+span*index/maxi(1,total)
    draw_line(Vector2(pos,CHART.position.y-3),Vector2(pos,CHART.end.y+2),Color(WHITE,.5),1.25)
    for i in 2:
        var rec=shown[i]
        var line=PackedVector2Array()
        for j in rec.frames:
            var f=clampf((high-rec.trace[j][key])/(high-low),0.,1.)
            line.append(Vector2(left+span*j/maxi(1,rec.frames-1),CHART.position.y+CHART.size.y*f))
        if line.size()>1:
            draw_polyline(line,Color(TINT[i],.8),1.55,true)
        var at=line[number(rec)]
        draw_circle(at,6.,BASE,true,-1,true)
        draw_circle(at,4.,TINT[i],true,-1,true)
    area(CHART.grow(6.),"scrub","Потяните метку. Проходы Монте-Карло не соответствуют физическому времени.")

func controls():
    var text="Пауза" if running else ("Повтор" if index>=total else "Пуск")
    button(Rect2(24,819,129,38),text,"play","Воспроизвести шаги выборки с начала или с текущего кадра.",false,SEA,16,true)
    button(Rect2(162,819,115,38),"В начало","first","Показать исходный объём обеих ячеек.")
    button(Rect2(286,819,108,38),"Итог","last","Показать последние кадры.")
    var playback="Проход   "+str(shown[0].trace[number(shown[0])].at) if shown[0].done==shown[1].done else "Кадры   %d  /  %d"%[number(shown[0]),number(shown[1])]
    label(524,844,playback,16,PALE,true,.5)
    button(Rect2(668,819,123,38),"Центроиды","plain","Среднее положение центра молекулы по квантовому пути.",not cloud,ICE)
    button(Rect2(800,819,118,38),"Облако","cloud" if both_ready() else "","Последние пути каждой молекулы целиком.",cloud,ICE)
    button(Rect2(933,819,139,38),"Вращать","spin","Медленно вращать обе ячейки. Клавиша R.",rotating)
    button(Rect2(1081,819,134,38),"За H₂","focus" if chosen>=0 else "","Взять выбранную молекулу в центр. Клавиша F.",track)
    button(Rect2(1224,819,192,38),"Сбросить вид","home","Вернуть исходную камеру. Клавиша H.",false,ICE)

func both_ready()->bool:
    return shown[0].final and shown[1].final



func send_medium():
    if not both_ready():
        notify("Завершите оба опыта перед переносом в «Эхо».")
        return
    var folder=sample.destination.path_join("Media")
    var tool=base.path_join("material.py")
    if DirAccess.make_dir_recursive_absolute(folder)!=OK or not FileAccess.file_exists(tool):
        notify("Проверьте папку вывода и наличие material.py.",6.)
        return
    var target=folder.path_join("Pressure-"+str(OS.get_process_id())+"-"+str(Time.get_ticks_msec())+".axv")
    var lines=[]
    var status=OS.execute("python3",["-B",tool,shown[0].file,shown[1].file,target],lines,true)
    if status!=0 or not FileAccess.file_exists(target):
        notify("Не удалось получить модуль сжатия. Нужны разные объёмы после подготовки и Python 3.",6.)
        return
    last_medium=target
    recent=folder
    var game=OS.get_environment("AXIOM_ECHO_PROGRAM")
    var ready=not checking and FileAccess.file_exists(game) and OS.create_process(game,["--echo",target])>0
    var text="В «Эхо» ячейка A слева и B справа. Модуль сжатия оценён по флуктуациям объёма." if ready else "Среды для игры записаны в "+target
    if mini(shown[0].means.samples,shown[1].means.samples)<100:
        text+=" Короткая выборка."
    notify(text,7.)
    queue_redraw()

func to_folder():
    var folder=recent if recent!="" else sample.destination
    if not checking and OS.shell_open(folder)!=OK:
        notify(folder,7.)

func send_scene(i:int):
    var rec=shown[i]
    if not rec.final:
        notify("Завершите выборку перед переносом в 3D.")
        return
    var exporter=OS.get_environment("AXIOM_THERMAL_EXPORTER")
    var viewer=OS.get_environment("AXIOM_THERMAL_GALLERY")
    var folder=sample.destination.path_join("Scenes")
    if not FileAccess.file_exists(exporter) or DirAccess.make_dir_recursive_absolute(folder)!=OK:
        notify("Проверьте папку вывода и наличие layers/glb96.py.",6.)
        return
    var unique=str(OS.get_process_id())+"-"+str(Time.get_ticks_msec())
    var target=folder.path_join("Pressure-%.1fK-%dPa-%s.glb"%[rec.temperature,roundi(rec.pressure*1.e6),unique])
    var lines=[]
    var status=OS.execute("python3",["-B",exporter,rec.file,target],lines,true)
    if status!=0 or not FileAccess.file_exists(target):
        notify("Проверьте наличие parents.csv рядом с AXN и доступность Python 3.",6.)
        return
    last_scene=target
    recent=folder
    var open=not checking and FileAccess.file_exists(viewer) and OS.create_process(viewer,["--gallery",target])>0
    notify(("Открываю в 3D   " if open else "Сцена сохранена   ")+target,6.)
    queue_redraw()

func send_pulse(i:int):
    var rec=shown[i]
    if not rec.final:
        notify("Завершите выборку, чтобы запустить движение.")
        return
    var script=OS.get_environment("AXIOM_THERMAL_OPEN")
    var id=chosen+1 if chosen>=0 else 22
    last_link=["--response",rec.file,"--molecule",str(id)]
    if not checking and (not FileAccess.file_exists(script) or OS.create_process(script,PackedStringArray(last_link),false)<=0):
        notify("Не удалось открыть «Отклик». Проверьте thermal/open.sh.")
        return
    running=false
    notify("Открываю итоговую конфигурацию. В новом окне нажмите Enter, чтобы толкнуть H₂   № "+str(id)+".")

func invoke(key:String):
    if key.begins_with("page"):
        page(int(key[-1]))
        return
    if key in ["new","open","resume"] and trial.busy():
        notify("Сначала завершите или отложите текущий расчёт.")
        return
    match key:
        "new":page(2)
        "folder":to_folder()
        "echo":send_medium()
        "open":browse(false)
        "resume":trial.launch(self,true)
        "halt":
            trial.pause()
            notify("Сохраняю ближайший кадр…")
        "mine","follow":
            if other:
                page(0)
                present(other,other_side,true)
                trial.follow=true
            else:
                notify("Идёт подготовка начальных координат.")
        _:
            if section==1:
                study.handle(self,key)
                return
            if section==2:
                trial.handle(self,key)
                return
    if section!=0:return
    if key.begins_with("pair"):
        select_group(int(key[-1]),seed_index,grid)
        return
    if key.begins_with("plot"):
        curve=int(key[-1])
        queue_redraw()
        return
    if key.begins_with("scene"):
        send_scene(int(key[-1]))
        return
    if key.begins_with("pulse"):
        send_pulse(int(key[-1]))
        return
    match key:
        "compression":
            if compare>0:
                select_group(2,seed_index)
            else:
                select_group(2,seed_index,0,1)
        "swap":select_group(2,seed_index,0,3-compare)
        "grid":
            if group in [0,2,4] and compare==0:
                select_group(group,seed_index,1-grid)
        "prev","next":
            var rep=1+posmod(seed_index-1+(1 if key=="next" else -1),3 if grid else 4)
            select_group(group,rep,grid,compare)
        "plain":
            cloud=false
            update()
        "cloud":
            if both_ready():
                running=false
                seek(total)
                cloud=not cloud
                update()
            else:
                notify("Облако доступно после завершения обоих опытов.")
        "spin":
            rotating=not rotating
            queue_redraw()
        "focus":
            if chosen<0:
                notify("Щёлкните на молекуле, чтобы отметить её в обеих ячейках.")
                return
            track=not track
            zoom=2.2 if track else 1.
            update()
        "home":home()
        "play":
            cloud=false
            if not running and index>=total:seek(0)
            running=not running
            elapsed=0.
            update()
        "first","last":
            running=false
            seek(total if key=="last" else 0)

func open_file(path:String):
    if trial.busy():
        notify("Дождитесь конца расчёта или отложите его.")
        return
    if DirAccess.dir_exists_absolute(path):
        for name in ["isobar.axn","4K.axp","hot.axp"]:
            if FileAccess.file_exists(path.path_join(name)):
                path=path.path_join(name)
                break
    if path.get_file()=="isobar.csv":
        path=path.get_base_dir().path_join("isobar.axn")
    if path.get_extension().to_lower()=="axp":
        if sample.input_type(path)<0:
            notify("Для нового опыта нужен завершённый образец 4K.axp или hot.axp.")
            return
        trial.source=2
        trial.filename=path
        page(2)
        return
    var rec=load_run(path,false)
    if rec:
        page(0)
        present(rec,1,true)
        if not rec.final:
            notify("Сохранено "+str(rec.done)+" проходов. Нажмите «Продолжить», чтобы закончить опыт.",6.)

func drop_files(names:PackedStringArray):
    if names.size()>0:open_file(names[0])

func browse(source:bool):
    if picker:picker.queue_free()
    picker=FileDialog.new()
    picker.access=FileDialog.ACCESS_FILESYSTEM
    picker.file_mode=FileDialog.FILE_MODE_OPEN_FILE
    picker.title="Выбор начального состояния" if source else "Открыть опыт"
    picker.filters=PackedStringArray(["*.axp ; 4K.axp или hot.axp"]) if source else PackedStringArray(["*.axn,*.axp ; Опыт AXN или исходный образец AXP"])
    var dir=sample.samples if source else sample.destination
    if other and not source:dir=other.file.get_base_dir()
    if DirAccess.dir_exists_absolute(dir):picker.current_dir=dir
    add_child(picker)
    picker.file_selected.connect(open_file)
    picker.popup_centered_ratio(.72)
    running=false
    rotating=false

func _notification(what):
    if what==NOTIFICATION_WM_CLOSE_REQUEST:
        if trial and trial.busy():
            trial.exiting=true
            trial.pause()
            notify("Сохраняю опыт перед выходом…",10.)
        else:
            get_tree().quit()

func _process(delta):
    if fatal!="" or shown.size()!=2:return
    trial.tick(self,delta)
    if remaining>0.:
        remaining-=delta
        if remaining<=0.:
            notice=""
            queue_redraw()
    if running:
        elapsed+=delta*22.
        if elapsed>=1.:
            var count=mini(5,int(elapsed))
            elapsed-=floorf(elapsed)
            if index+count>=total:running=false
            seek(index+count)
    if rotating and drag=="":
        yaw+=.36*delta
        update()

func press(k:int,e):
    if e.echo and not k in [KEY_LEFT,KEY_RIGHT,KEY_DOWN,KEY_UP]:return
    if k==KEY_TAB:
        page(1 if section==0 else 0)
        return
    if k==KEY_E and not trial.busy():
        invoke("echo")
        return
    if k==KEY_O:
        invoke("open")
        return
    if k==KEY_N:
        invoke("new")
        return
    if k==KEY_ESCAPE:
        if section:page(0)
        else:
            chosen=-1
            home()
        return
    if section==2:
        if k in [KEY_KP_ENTER,KEY_ENTER]:invoke("launch")
        return
    if section==1:
        study.key(self,k)
        return
    if k>=KEY_1 and k<=KEY_6:
        invoke("pair"+str(k-KEY_1))
        return
    match k:
        KEY_SPACE:invoke("play")
        KEY_HOME:invoke("first")
        KEY_END:invoke("last")
        KEY_LEFT,KEY_RIGHT:
            running=false
            seek(index+(1 if k==KEY_RIGHT else -1)*(10 if e.shift_pressed else 1))
        KEY_UP,KEY_DOWN:
            chosen=0 if chosen<0 else posmod(chosen+(1 if k==KEY_UP else -1),96)
            update()
        KEY_PAGEUP:invoke("prev")
        KEY_PAGEDOWN:invoke("next")
        KEY_C:invoke("cloud")
        KEY_R:invoke("spin")
        KEY_F:invoke("focus")
        KEY_H:invoke("home")
        KEY_B:invoke("compression")
        KEY_G:invoke("scene0" if e.shift_pressed else "scene1")
        KEY_P:invoke("pulse0" if e.shift_pressed else "pulse1")

func slide():
    if drag=="scrub":
        running=false
        seek(roundi((cursor.x-CHART.position.x)*total/CHART.size.x))
    elif drag.begins_with("set"):
        trial.slide(self,drag,cursor.x)

func _input(e):
    if fatal!="" or shown.size()!=2 or (picker and picker.visible):return
    if e is InputEventKey and e.pressed:
        press(e.keycode,e)
        return
    if e is InputEventMouseMotion:
        cursor=e.position
        if drag.begins_with("orbit"):
            if cursor.distance_to(anchor)>3. or moved:
                moved=true
                yaw-=e.relative.x*.009
                pitch=clampf(pitch+e.relative.y*.008,-1.45,1.45)
                update()
        else:
            slide()
            queue_redraw()
        return
    if not e is InputEventMouseButton:return
    cursor=e.position
    var key=hit(cursor)
    if key.begins_with("orbit") and e.pressed and e.button_index in [MOUSE_BUTTON_WHEEL_UP,MOUSE_BUTTON_WHEEL_DOWN]:
        zoom=clampf(zoom*(1.11 if e.button_index==MOUSE_BUTTON_WHEEL_UP else 1./1.11),.65,3.8)
        update()
        return
    if e.button_index!=MOUSE_BUTTON_LEFT:return
    if not e.pressed:
        if drag.begins_with("orbit") and not moved:
            var side=int(drag[-1])
            chosen=cells[side].pick(cursor-SITES[side].position)
            if chosen<0 and track:
                track=false
                zoom=1.
            update()
        drag=""
        return
    if key.begins_with("orbit") or key.begins_with("set") or key=="scrub":
        anchor=cursor
        drag=key
        moved=false
        slide()
    elif key!="":
        invoke(key)
    queue_redraw()
