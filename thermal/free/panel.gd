extends "res://ink.gd"

const AREA=Rect2(34,128,916,490)
const PLOT=Rect2(90,691,1298,75)
const SLIDER=Rect2(1062,438,261,32)
const RATES=[300,1000,2000,5000,10000]
const SPEEDS=[500,800,1200,1500]
const TYPES=["Сборка","Газ","Слабый удар","Сильный удар"]
const DEMOS=["demo-cool","demo-gas","demo-slow","demo-fast"]
const LEVELS=["demo","5009","5011"]
const BUDGETS=[950,800,850]
const AXES=["Наружу","Внутрь","+X","−X","+Y","−Y","+Z","−Z"]
const METRICS=["Энергия","Группа","Радиус","Расстояние"]
const HOME="user://vacuum-levels.cfg"

var base:=""
var fatal:=""
var folder:=""
var lineage
var stages
var recorder
var physics
var game
var quantum
var table
var trial
var display
var system
var level:=0
var challenge:=""
var attempt:=0
var target:=-1
var high_scores:=[0,0,0]
var section:=0
var branch:=0
var qbranch:=0
var qsource:="demo"
var marker:=23
var restore_marker:=23
var mode:=0
var yaw:=.58
var tilt:=-.42
var zoom:=1.
var follow:=false
var wide:=false
var spin:=false
var trail:=true
var speed:=700
var axis:=0
var rate:=2
var curve:=0
var current:={}
var picker:FileDialog
var dragging:=""
var origin=Vector2.ZERO
var moved:=false
var saved:=""
var scene:=""
var last_link:=[]
var hover:=-1
var source:=""
var movie_mode:=false

func _ready():
    setup()
    get_tree().auto_accept_quit=false
    get_window().files_dropped.connect(drop_files)
    var args=OS.get_cmdline_user_args()
    checking="--test" in args
    movie_mode="--film" in args
    folder=OS.get_environment("AXIOM_THERMAL_HOME")
    if folder=="":
        folder=OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS)
        if folder=="":folder=OS.get_user_data_dir()
        folder=folder.path_join("AXIOM")
    folder=folder.path_join("Vacuum")
    source=OS.get_environment("AXIOM_THERMAL_SAMPLE")
    lineage=load(base.path_join("lineage.gd"))
    recorder=load(base.path_join("flight.gd"))
    if recorder==null or not recorder.available():
        fail("Не удалось открыть библиотеку свободных образцов для Linux x86-64.")
        return
    var stage_class=load(base.path_join("stage.gd"))
    var view_class=load(base.path_join("display.gd"))
    var table_class=load(base.path_join("study.gd"))
    var setup_class=load(base.path_join("trial.gd"))
    if not stage_class or not view_class or not setup_class or not table_class:
        fail("Не удалось загрузить часть инструментов.")
        return
    stages=stage_class.new()
    add_child(stages)
    stages.create(1 if "--fast" in args else 2)
    display=view_class.new()
    table=table_class.new()
    if not table.initialize(base):
        fail("Нет сводки опытов.")
        return
    trial=setup_class.new()
    trial.initialize(self)
    if not select_demo(0):
        fail("Не удалось прочитать образец. "+notice)
        return
    var config=ConfigFile.new()
    if not checking and config.load(HOME)==OK:
        for i in 3:
            var best=int(config.get_value("best",LEVELS[i],0))
            if best>0 and best<=BUDGETS[i]:high_scores[i]=best
    var k=args.find("--file")
    if k>=0 and k+1<args.size():
        load_input(args[k+1])
    elif "--game" in args:switch_to(1)
    elif "--paths" in args:switch_to(2)
    elif "--table" in args:switch_to(3)
    elif "--new" in args:switch_to(4)
    k=args.find("--molecule")
    if k>=0 and k+1<args.size() and section!=1:
        marker=clampi(int(args[k+1])-1,0,95)
        if section==4:trial.selected=marker
        refresh()
    queue_redraw()

func fail(reason):
    fatal=reason
    queue_redraw()

func root_input()->String:
    if section==2:
        var packet=lineage.packet(self)
        if packet=="":return ""
        var model=recorder.new()
        if not model.load_world(packet) or model.plan.elapsed<quantum.source_fs:return ""
        return lineage.resolve(self,model)
    return lineage.resolve(self,game if section==1 else physics)

func unique_name(prefix:String,ext:String)->String:
    if DirAccess.make_dir_recursive_absolute(folder)!=OK:return ""
    var stem=prefix+"-"+Time.get_datetime_string_from_system().replace(":","-")
    for k in 1000:
        var name=folder.path_join(stem+("" if k==0 else "-"+str(k))+ext)
        if not FileAccess.file_exists(name) and not DirAccess.dir_exists_absolute(name):
            return name
    return ""

func protect(model)->bool:
    if model==null:return true
    model.pause()
    if not model.dirty:return true
    return save(model)

func save(model=null)->bool:
    if model==null:model=system
    if not model or model.pending or model.running:return false
    var path=unique_name("H2",".axu")
    if path=="" or not model.save(path):
        notify("Запись не сохранена. "+model.error,6.)
        return false
    saved=path
    notify("Сохранено   "+path,5.)
    return true

func save_scene()->bool:
    if section>2 or system.last()==0:return false
    var file=unique_name("RPMD" if section==2 else "H2",".glb")
    var tool=OS.get_environment("AXIOM_THERMAL_EXPORTER")
    var args=["-B",tool]
    if section==2:
        var packet=lineage.packet(self)
        if packet=="":
            notify("Для номеров зарядов поместите исходную запись source.axu рядом с AXY.",6.)
            return false
        args.append_array([quantum.file,file,"--packet",packet])
        quantum.playing=false
    else:
        if system.pending or system.running:return false
        if system.dirty or system.saved=="":
            if not save():return false
        args.append_array([system.saved,file])
    var result=[]
    if file=="" or not FileAccess.file_exists(tool) or OS.execute("python3",args,result,true)!=0:
        notify("Сцена не сохранена. Проверьте папку и наличие Python 3.",5.)
        return false
    scene=file
    notify("Сцена с движением   "+scene,6.)
    return true

func reset_view():
    yaw=.29
    tilt=-1.24
    zoom=1.
    wide=false
    follow=false
    hover=-1

func show_model(which:int,model):
    system=model
    section=which
    reset_view()
    mode=0
    curve=0 if which==0 else 3
    refresh()

func select_demo(k:int)->bool:
    if not protect(physics):return false
    var next=recorder.new()
    var path=base.path_join("data/"+DEMOS[k]+".axu")
    if not next.load_world(path,[10000,30000,12000,12000][k]):
        notify(next.error)
        return false
    physics=next
    branch=k
    marker=23
    show_model(0,physics)
    wide=k==1
    if k==3:zoom=1.14
    if k>1:
        curve=3
        speed=1200 if k==3 else 500
    refresh()
    return true

func load_input(file:String)->bool:
    var is_dir=DirAccess.dir_exists_absolute(file)
    if file.get_extension().to_lower()=="axy" and not is_dir:
        return select_quantum(-1,file)
    if is_dir and FileAccess.file_exists(file.path_join("motion.axy")):
        return select_quantum(-1,file.path_join("motion.axy"))
    if is_dir and FileAccess.file_exists(file.path_join("vacuum.axu")):
        file=file.path_join("vacuum.axu")
        is_dir=false
    if is_dir:
        if not DirAccess.dir_exists_absolute(file.path_join("input/1/origin/feed")):
            notify("В этой папке нет 24 исходных камер.")
            return false
        trial.custom=file
        trial.choice=2
        switch_to(4)
        return true
    if file.get_extension().to_lower()!="axu":
        notify("Откройте запись .axu или движение .axy")
        return false
    var next=recorder.new()
    if not next.load_world(file):
        notify("Файл не открыт.  "+next.error,6.)
        return false
    if not protect(physics):return false
    if section==1 and not protect(game):return false
    if quantum:quantum.playing=false
    physics=next
    branch=-1
    marker=physics.events.back().molecule-1 if physics.events.size()>0 else physics.frames.back().outer
    if physics.events.size()>0:
        physics.seek(mini(physics.last(),int(physics.events.back().at/20)+100))
    show_model(0,physics)
    if physics.events.size()>0:
        curve=3
        speed=clampi(roundi(physics.events.back().delta.length()),100,2000)
    notify("Открыт файл   "+file.get_file())
    return true

func select_game(k:int)->bool:
    if section==0:restore_marker=marker
    if game:game.pause()
    var next=recorder.new()
    if not next.load_world(base.path_join("data/"+LEVELS[k]+"-cool.axu"),10000):
        notify(next.error)
        return false
    level=k
    game=next
    target=game.frames[500].outer
    marker=target
    attempt=0
    axis=0
    speed=650
    challenge="ready"
    show_model(1,game)
    face()
    return true

func select_quantum(k:int,file:="",id:="")->bool:
    var next=load(base.path_join("quantum.gd")).new()
    if file=="":
        if id=="":id=qsource if qsource!="" else "demo"
        file=base.path_join("quantum/"+id+"/k"+str([0,500,1200][k])+"/motion.axy")
    if not next.load_data(file):
        notify(next.error,5.)
        return false
    if section==0:restore_marker=marker
    if system and section<2:system.pause()
    if quantum:quantum.playing=false
    quantum=next
    qbranch=k
    qsource=id
    marker=next.marker
    show_model(2,next)
    face()
    mode=1
    zoom=1.14
    refresh()
    return true

func switch_to(k:int):
    if section==0:restore_marker=marker
    if system:
        if section==2:system.playing=false
        elif section<2:system.pause()
    spin=false
    hover=-1
    if k==0:
        marker=restore_marker
        show_model(0,physics)
        if branch==1:wide=true
    elif k==1:
        if not game:select_game(0)
        else:
            marker=target
            axis=0
            show_model(1,game)
            face()
    elif k==2:
        if not quantum:select_quantum(0)
        else:
            marker=quantum.marker
            show_model(2,quantum)
    else:
        section=k
    refresh()

func face():
    if section>=3:return
    var f=system.frames[system.at]
    var v=f.r[marker]-f.center
    if v.length()>.01:
        var look=stages.rotation_for(v)
        yaw=look.x-.81
        tilt=look.y*.81
    refresh()

func refresh():
    if section<3 and system and system.at>=0:
        current=system.frames[system.at]
        var pts=PackedVector3Array()
        if section==2:pts=quantum.cloud()
        else:stages.width=system.plan.width
        var draw_mode=0 if mode==1 and section==2 and pts.is_empty() else mode
        stages.paint(current,marker,draw_mode,yaw,tilt,zoom,follow,wide,pts)
    queue_redraw()

func play_attempt():
    if game.running or game.pending:return
    if challenge!="ready":
        game.seek(500)
        if not game.trim(500,true):return
    marker=target
    game.seek(500)
    zoom=.88
    follow=false
    attempt=speed
    if game.hit(target,speed,0,300):
        challenge="running"
        refresh()
    else:notify(game.error)

func result():
    if game.last()!=800 or game.events.size()!=1:return
    var final=game.frames.back()
    var gap=game.nearest(target)
    var good=final.largest==95 and gap>=10.
    challenge="won" if good else ("retained" if final.largest==96 else "missed")
    if good and attempt>BUDGETS[level]:challenge="over"
    if challenge=="won" and (high_scores[level]==0 or attempt<high_scores[level]):
        high_scores[level]=attempt
        if not checking and not movie_mode:
            var config=ConfigFile.new()
            for i in 3: config.set_value("best",LEVELS[i],high_scores[i])
            if config.save(HOME)!=OK:notify("Результат сохранён только до закрытия.")
    queue_redraw()

func impulse():
    if section==1:
        play_attempt()
        return
    if section!=0 or physics.pending or physics.running:return
    var i=physics.at
    if physics.dirty and i<physics.last() and not save(physics):return
    if physics.hit(marker,speed,axis,300):
        curve=3
        refresh()
    else:notify(physics.error if physics.error!="" else "Нельзя добавить импульс в этом кадре")

func pick_file(is_folder:=false):
    if not picker:
        picker=FileDialog.new()
        picker.access=FileDialog.ACCESS_FILESYSTEM
        picker.file_selected.connect(load_input)
        picker.dir_selected.connect(load_input)
        picker.use_native_dialog=false
        add_child(picker)
    picker.file_mode=FileDialog.FILE_MODE_OPEN_DIR if is_folder else FileDialog.FILE_MODE_OPEN_FILE
    picker.title="Каталог 24 камер" if is_folder else "Запись свободного образца"
    picker.clear_filters()
    if not is_folder:
        picker.add_filter("*.axu, *.axy","AXIOM")
    picker.current_dir=source if is_folder else (folder if DirAccess.dir_exists_absolute(folder) else base.path_join("data"))
    picker.popup_centered_ratio(.72)

func drop_files(files):
    if files.size()>0:load_input(files[0])

func trace():
    last_link=[]
    var src=root_input()
    var runner=base.get_base_dir().get_base_dir().path_join("AXIOM")
    if src.is_empty() or not DirAccess.dir_exists_absolute(src.path_join("input/1/origin/feed")) or not FileAccess.file_exists(runner):
        notify("Для истории нужны исходные камеры и лаборатория из полного комплекта.")
        return
    last_link=[runner,"--trace96",src,str(marker+1)]
    if not checking and OS.create_process(runner,last_link.slice(1))<=0:
        notify("Не удалось открыть историю.")
    else:notify("История H₂ № %d   ·   исходные заряды и связь"%(marker+1))

func open_folder():
    if DirAccess.make_dir_recursive_absolute(folder)!=OK:
        notify("Не открылась папка результатов.")
        return
    if not checking:OS.shell_open(folder)

func seek(i:int):
    if section>=3:return
    system.seek(i)
    refresh()

func invoke(key:String):
    if key=="":return
    if key.begins_with("page"):
        switch_to(int(key.right(1)))
        return
    if key=="qpick":
        if qsource.is_valid_int():table.chosen=int(qsource)
        if qbranch>=0:table.qchoice=qbranch
        table.page=1
        switch_to(3)
        return
    if key=="qdemo":select_quantum(maxi(qbranch,0),"","demo");return
    if key=="open":pick_file();return
    if key=="folder":open_folder();return
    if key=="save":save();return
    if key=="scene":save_scene();return
    if key=="pick":pick_file(true);return
    if section==3:table.invoke(self,key);return
    if section==4:trial.invoke(self,key);return
    var n=int(key.right(1))
    if key.begins_with("demo"):
        if section==0:select_demo(n)
        elif section==1:select_game(n)
        elif section==2:select_quantum(n)
        return
    if key.begins_with("mode"):
        mode=n
        if mode==1 and section==2 and quantum.cloud().is_empty():
            quantum.seek(0 if quantum.at<quantum.last()/2 else quantum.last())
    if key.begins_with("axis"):axis=n
    if key.begins_with("power"):speed=SPEEDS[n]
    if key.begins_with("metric"):curve=n
    match key:
        "cloud_first","cloud_last":
            mode=1
            if key=="cloud_last" and quantum.speed>700:wide=true
            if key=="cloud_first":wide=false
            seek(0 if key=="cloud_first" else system.last())
            if key=="cloud_first" and quantum.initial.is_empty():notify("В папке нет исходных срезов paths.axz")
        "start":seek(0)
        "release":
            if section==2:seek(0)
            else:seek(int(system.plan.release/20))
        "end":seek(system.last())
        "play":
            if section==1 and challenge=="running":
                game.running=not game.running
                if game.running:game.at=game.last()
            else:
                system.toggle_play()
        "rate":rate=(rate+1)%RATES.size()
        "slow":speed=clampi(speed-25,100,2000)
        "fast":speed=clampi(speed+25,100,2000)
        "trail":trail=not trail
        "more":
            if section==0:
                physics.advance(100)
        "reset":
            if section==1:
                if game.running or game.pending:game.pause()
                game.trim(500,true)
                marker=target
                challenge="ready"
                reset_view()
                face()
            elif section==0 and physics.events.size():
                if physics.dirty and not save():return
                physics.trim(int(physics.events.back().at/20),true)
        "fire":impulse()
        "focus":follow=not follow
        "spin":spin=not spin
        "wide":
            wide=not wide
            follow=false
            zoom=1.
        "home":reset_view()
        "face":face()
        "trace":trace()
        "prior","next","outer":
            if section!=1:
                if key=="outer":marker=current.outer if section==0 else quantum.marker
                else:marker=posmod(marker+(1 if key=="next" else -1),96)
                face()
        "retry":
            if section==1:
                invoke("reset")
        "next_level":
            if section==1:select_game((level+1)%3)
        "copy":
            if section==1 and not game.pending and not game.running:
                if not save(game):return
                load_input(saved)
    refresh()

func draw_header():
    for k in [2,1,0]:
        var v=Vector2(43,26+k*6)
        draw_colored_polygon(PackedVector2Array([v+Vector2(-17,0),v+Vector2(0,-8),v+Vector2(17,0),v+Vector2(0,8)]),[SEA,SUN,ICE][k])
    label(74,41,"AXIOM",23,WHITE,true)
    label(177,41,"/",21,DIM)
    label(204,41,"Вакуум",22,PALE,true)
    var x=320
    for i in 5:
        var w=[109,142,145,111,125][i]
        button(Rect2(x,14,w,38),["Образец","Выбить одну","128 срезов" if not quantum or qbranch>=0 else "Пути","12 опытов","Свой опыт"][i],"page"+str(i),
            ["Соберите группу, прокрутите время и воздействуйте на любую молекулу","Три цели. Отделите одну молекулу с наименьшим толчком","Свободные квантовые пути при 4,2 K. Приближённое движение RPMD","Повторяемость и проверка верхней границы энергии","Измените охлаждение или начните с зарядов"][i],
            section==i,SUN if i==1 else SEA,15)
        x+=w+7
    var idle=section<2 and not system.pending and not system.running
    button(Rect2(1011,14,108,38),"Открыть…","open","Открыть AXU или AXY   ·   O")
    button(Rect2(1127,14,88,38),"Папка","folder","Открыть каталог сохранений")
    button(Rect2(1223,14,62,38),"GLB","scene" if (idle or section==2) and system.last()>0 else "","Экспортировать все кадры в 3D   ·   G")
    button(Rect2(1293,14,123,38),"Сохранить","save" if idle else "","Сохранить всю запись в AXU   ·   S",false,SEA,15,idle)
    draw_line(Vector2(0,66),Vector2(1440,66),BORDER)

func _draw():
    begin_page()
    if fatal!="":
        label(720,440,fatal,24,ERROR,true,.5,1310.)
        return
    if not system:return
    draw_header()
    if section==3:table.paint(self)
    elif section==4:trial.paint(self)
    else:display.paint(self)
    foot(["ЛКМ   Выбрать H₂     ·     Перетаскивание   Поворот     ·     Колесо   Масштаб     ·     Enter   Удар     ·     Пробел   Пауза","←   →   По кадрам      ·      −   +   Сила толчка      ·      Enter   Попытка      ·      Z   Вернуть момент до удара","PgUp / PgDn   Старт     ·     C   Все срезы в первом или последнем кадре     ·     Пробел   Пуск","Все 12 стартов входят в итог. Демонстрационный пример в таблицу не входит.","Силы действуют между всеми парами. После отключения охлаждения внешних сил нет."][section])

func _notification(what):
    if what==NOTIFICATION_WM_CLOSE_REQUEST:
        if physics:
            if not protect(physics):
                notify("Не удалось сохранить расчёт.  S — повторить, Shift + Esc — выйти.",7.)
                return
        if game:game.pause()
        get_tree().quit()

func _process(dt):
    if fatal!="" or not system:return
    if remaining>0.:
        remaining-=dt
        if remaining<=0.:
            notice=""
            queue_redraw()
    trial.tick(self,dt)
    if section>2:return
    var changed=false
    if section==2:changed=quantum.advance_clock(dt,maxi(100,int(RATES[rate]/4)))
    else:
        changed=system.advance_clock(dt,RATES[rate],false)
        if system.error!="":
            notify(system.error)
            system.error=""
        if section==1 and challenge=="running" and not game.pending and not game.running and game.last()==800:result()
    if spin:
        yaw+=.28*dt
        changed=true
    if changed:refresh()

func press(e):
    var k=e.keycode
    if e.echo and not k in [KEY_LEFT,KEY_RIGHT,KEY_DOWN,KEY_UP,KEY_EQUAL,KEY_MINUS]:return
    if k==KEY_TAB:
        switch_to(posmod(section+(-1 if e.shift_pressed else 1),5))
        return
    if k==KEY_O:invoke("open");return
    if k==KEY_N:invoke("page4");return
    if k==KEY_ESCAPE:
        if e.shift_pressed:get_tree().quit()
        elif section!=0:switch_to(0)
        else:
            system.pause()
            reset_view()
            refresh()
        return
    if section==2 and k in [KEY_PAGEUP,KEY_PAGEDOWN]:
        var idx=int(qsource)-5000 if qsource.is_valid_int() else 0
        idx=posmod(idx+(1 if k==KEY_PAGEDOWN else -1),13)
        select_quantum(maxi(qbranch,0),"","demo" if idx==0 else str(5000+idx))
        return
    if section>=3:
        if section==3 and k in [KEY_LEFT,KEY_RIGHT]:invoke("study"+str(posmod(table.page+(1 if k==KEY_RIGHT else -1),3)))
        if section==3 and k in [KEY_ENTER,KEY_KP_ENTER]:invoke(["regenerate","qopen","setupvariant"][table.page])
        if k in [KEY_ENTER,KEY_KP_ENTER] and section==4:invoke("launch")
        return
    if k>=KEY_1 and k<=KEY_4 and (section==0 or k<KEY_4):
        invoke("demo"+str(k-KEY_1))
        return
    match k:
        KEY_LEFT,KEY_RIGHT:
            seek(system.at+(1 if k==KEY_RIGHT else -1)*(10 if e.shift_pressed else 1))
        KEY_SPACE:invoke("play")
        KEY_HOME:invoke("start")
        KEY_END:invoke("end")
        KEY_ENTER,KEY_KP_ENTER:invoke("fire")
        KEY_MINUS,KEY_KP_SUBTRACT:invoke("slow")
        KEY_PLUS,KEY_EQUAL,KEY_KP_ADD:invoke("fast")
        KEY_UP:invoke("next")
        KEY_DOWN:invoke("prior")
        KEY_R:invoke("spin")
        KEY_A:invoke("wide")
        KEY_C:invoke("mode"+("0" if mode==1 else "1"))
        KEY_B:invoke("mode"+("0" if mode==2 else "2"))
        KEY_H:invoke("home")
        KEY_F:invoke("focus")
        KEY_Z:invoke("reset")
        KEY_S:if section<2:invoke("save")
        KEY_G:invoke("scene")
        KEY_T:invoke("trace")

func slide():
    if dragging=="time":
        seek(roundi(clampf((cursor.x-PLOT.position.x)/PLOT.size.x,0.,1.)*system.last()))
    elif dragging=="speed":
        if section!=1 or challenge!="running":
            speed=100+25*roundi(76.*clampf((cursor.x-SLIDER.position.x)/SLIDER.size.x,0.,1.))
        queue_redraw()
    elif dragging.begins_with("tune"):
        trial.slide(self,dragging)
        queue_redraw()

func _input(e):
    if fatal!="" or not system or (picker and picker.visible):return
    if e is InputEventKey and e.pressed:
        press(e)
        return
    if e is InputEventMouseMotion:
        cursor=e.position
        if dragging=="camera" and (moved or cursor.distance_to(origin)>3.):
            moved=true
            yaw-=e.relative.x*.008
            tilt=clampf(tilt+e.relative.y*.008,-1.47,1.47)
            refresh()
        elif dragging!="":slide()
        else:
            var id=stages.at_point(cursor-AREA.position) if section<3 and AREA.has_point(cursor) else -1
            hover=id
            queue_redraw()
    if not e is InputEventMouseButton:return
    cursor=e.position
    if e.pressed and section<3 and AREA.has_point(cursor) and e.button_index in [MOUSE_BUTTON_WHEEL_UP,MOUSE_BUTTON_WHEEL_DOWN]:
        zoom=clampf(zoom*(1.12 if e.button_index==MOUSE_BUTTON_WHEEL_UP else 1./1.12),.12,3.8)
        refresh()
        return
    if e.button_index!=MOUSE_BUTTON_LEFT:return
    if e.pressed:
        var key=hit(cursor)
        if key in ["speed","time"] or key.begins_with("tune"):
            dragging=key
            slide()
        elif key!="":invoke(key)
        elif section<3 and AREA.has_point(cursor):
            dragging="camera"
            origin=cursor
            moved=false
            if e.double_click:invoke("home")
    else:
        if dragging=="camera" and not moved and section<3 and AREA.has_point(cursor):
            var i=stages.at_point(cursor-AREA.position)
            if i>=0:
                if section==1:notify("В этом задании выбрана H₂ № %d. Другую молекулу можно выбрать на вкладке «Образец»."%(target+1))
                else:marker=i
                refresh()
        dragging=""
