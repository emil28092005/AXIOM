extends "res://ink.gd"

const BASIS=["cc-pvdz","cc-pvtz"]
const TITLES=["Столкновение","Задачи","Волна","Карта","Заряды"]
const SHOTS=["symmetric","primary","mirror","two","five","eight","twelve","sixteen"]
const TIMING=[0.,.5,-.5,2.,5.,8.,12.,16.]
const ELEMENTS=["HHH","HDH","DHH","HHD","DDD","HH"]
const STEPS=[.05,.5,2.]
const RATES=[1.,4.,8.,20.,80.]
const PLOT=Rect2(104,620,794,107)
const SCRUB=Rect2(258,797,810,46)
const FILE_NAME="user://third-v1.cfg"
const LEVELS=[
    ["Два слева","HHH",1.8,"12",1.60,9.,.5,"Синхронно — не получится. Оставь полфемтосекунды между ударами."],
    ["Слабая связь","HHH",.25,"12",.055,.10,10.,"Пусть правый атом придёт вторым. Попробуй задержку около 10 фс."],
    ["Тяжёлый центр","HDH",1.8,"23",1.00,9.,.5,"Повтори удачный первый опыт. Масса среднего ядра теперь почти вдвое больше."]
]

var base:=""
var fatal:=""
var folder:=""
var rec
var stage
var controls
var atlas
var modes
var sources
var basis="cc-pvtz"
var section:=0
var previous:=0
var material_view:=1
var density:=false
var contours:=false
var focus:=-1
var gain:=0.
var movie_mode:=false
var lab:={}
var game:={}
var wave:={}
var match_shot:={}
var coordinates:={}
var rate:=2
var playing:=false
var clock:=0.
var mark:=0
var fs:=100.
var running:=false
var level:=0
var attempt:=0
var tried:=false
var success:=false
var wins:=[false,false,false]
var feedback:=""
var feedback_color=PALE
var chosen_energy=1.80
var chosen_delay=.50
var elements="HHH"
var increment=0
var view_range=0
var show_classic=true
var selected_mode=-1
var overlay_index=1
var picker:FileDialog
var dragging=""
var saved=""
var scene=""
var seed_value=31
var curve=0
var queued:=""
var source_order=3
var source_hit=-1
var pending_open=""
var refs={}
var game_lag=0.
var forecast_key=[]
var prediction=""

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
    folder=folder.path_join("Third")
    for path in ["record","stage","controls","atlas","modes","source"]:
        var script=load(base.path_join(path+".gd"))
        if not script:
            fail("Не удалось открыть инструмент "+path+".")
            return
        match path:
            "record":rec=script.new()
            "stage":stage=script.new()
            "controls":controls=script.new()
            "atlas":atlas=script.new()
            "modes":modes=script.new()
            "source":sources=script.new()
    rec.base=base
    if rec.table(basis)<0:basis=BASIS[0]
    add_child(stage)
    stage.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    stage.create(base,checking)
    var config=ConfigFile.new()
    if not checking and config.load(FILE_NAME)==OK:
        for i in 3:
            wins[i]=config.get_value("passed",str(i),false)==true
    if not demo():
        fail("Не удалось открыть стартовое столкновение.")
        return
    var k=args.find("--file")
    if k>=0 and k+1<args.size():
        load_input(args[k+1])
    elif "--game" in args:navigate(1)
    elif "--wave" in args:navigate(2)
    elif "--table" in args:navigate(3)
    elif "--charges" in args:navigate(4)
    elif "--new" in args:seek(0.)

func fail(message):
    fatal=message
    set_process(false)
    queue_redraw()

func demo()->bool:
    var data=rec.nuclei(rec.binary(base.path_join("data/"+basis+"/shot.ax3"),4000000))
    if data.is_empty():return false
    section=0
    set_lab(data,33.)
    return true

func shot():
    return game if section==1 else lab

func active():
    return wave if section==2 else shot()

func time_fs():
    return wave.frames[mark][0] if section==2 else mark*.1

func paint():
    if section<2:
        if not stage.show_atoms(rec,shot(),mark,material_view if density else 0,contours,focus,gain):
            density=false
            stage.show_atoms(rec,shot(),mark,0,false,focus,0.)
            notify("Ошибка распаковки электронной плотности. Показаны только ядра.")
    elif section==2:
        var ref=PackedFloat64Array()
        if not match_shot.is_empty():
            ref=rec.row(match_shot,clampi(roundi(time_fs()*10.),0,match_shot.count-1))
        stage.show_wave(rec,wave,mark,view_range,gain,show_classic,ref)
    else:
        stage.visible=false
    queue_redraw()

func seek(t):
    clock=clampf(t,0.,fs)
    if section<2:
        var stride=5 if density and material_view!=0 else 1
        mark=clampi(stride*roundi(clock*10./stride),0,shot().count-1)
    elif section==2:
        mark=clampi(roundi(clock/wave.step),0,wave.count-1)
    paint()

func time_step():
    if section==2:return wave.step
    return .5 if density and material_view!=0 else .1

func context(t):
    playing=false
    stage.reset()
    focus=-1
    gain=0.
    if section<2:
        var data=shot()
        fs=data.fs
        density=rec.density(data)
        controls.build_data(self,data)
        if section==0:
            elements=data.m.atoms
            chosen_energy=data.m.energy
            chosen_delay=data.m.delay
            seed_value=int(data.m.seed)
    elif section==2:fs=wave.fs
    seek(t)

func set_lab(data,t):
    lab=data
    basis=lab.m.basis
    source_order=lab.m.atoms.length()
    source_hit=-1
    context(t)

func ask(arguments):
    var data=rec.generate(arguments)
    if data.is_empty():notify("Не удалось рассчитать траекторию. "+rec.output,7.)
    return data

func args_of(m):
    var values=["--basis",m.basis,"--atoms",m.atoms,"--seed",str(int(m.seed)),
        "--energy",str(m.energy),"--delay",str(m.delay),"--distance",str(m.distance),
        "--substeps",str(int(m.per_fs)),"--fs",str(int(m.fs))]
    if m.has("photons"):
        values.append_array(["--photons64",Marshalls.utf8_to_base64(JSON.stringify(m.photons))])
    return values

func launch(e,d,a,t,other="",dist=7.):
    return ask(["--basis",other if other!="" else basis,"--atoms",a,"--delay",str(d if a.length()==3 else 0.),
        "--energy",str(e),"--seed",str(seed_value),"--distance",str(dist),"--fs",str(int(t))])

func duration():
    if chosen_energy>=1.55 and elements=="HHH" and absf(chosen_delay)<=16:return 100
    return maxi(100,ceili(17./sqrt(chosen_energy)*10.+absf(chosen_delay)*1.5))

func forecast():
    var key=[basis,chosen_energy,chosen_delay,elements]
    if key==forecast_key:return prediction
    forecast_key=key
    prediction=rec.bridge.forecast(base.path_join("data/"+basis+".bin"),elements,chosen_energy,chosen_delay,duration())
    return prediction

func simulate(extended=0):
    var t=extended if extended>0 else duration()
    var next
    if lab.m.has("photons") and chosen_energy==lab.m.energy and chosen_delay==lab.m.delay and elements==lab.m.atoms:
        var arguments=args_of(lab.m)
        arguments[arguments.find("--fs")+1]=str(int(t))
        next=ask(arguments)
    else:
        next=launch(chosen_energy,chosen_delay,elements,t)
        if lab.m.has("photons") and not next.is_empty():
            notify("Условия изменены. Новый расчёт начинается с нейтральных атомов.",6.)
    if next.is_empty():return false
    section=0
    set_lab(next,next.fs)
    return true

func flip():
    if section!=0:return
    var args=args_of(lab.m)
    if lab.m.direction>0:args.append("--reverse")
    var next=ask(args)
    if next.is_empty():return
    set_lab(next,0.)
    playing=true

func swap_basis(new_basis):
    if new_basis==basis:return
    if rec.table(new_basis)<0:
        notify("В этой сборке данный базис ещё недоступен.")
        return
    var t=time_fs()
    if section==0 or section==4:
        var a=args_of(lab.m)
        a[1]=new_basis
        if lab.m.direction<0:a.append("--reverse")
        var data=ask(a)
        if data.is_empty():return
        set_lab(data,t)
    elif section==1:
        basis=new_basis
        begin_game(level)
    elif section==2:
        var before=basis
        basis=new_basis
        if not open_wave(maxi(0,overlay_index),t):
            basis=before
    elif section==3:
        if not atlas.initialize(self,new_basis):return
        basis=new_basis
    queue_redraw()

func begin_game(index):
    var rule=LEVELS[index]
    var data=launch(rule[2],0.,rule[1],300 if rule[2]<1. else 100)
    if data.is_empty():return false
    section=1
    game=data
    level=index
    game_lag=0.
    attempt=0
    tried=false
    success=false
    feedback="Начальная запись. Оба удара одновременно."
    feedback_color=PALE
    increment=1
    context(0.)
    return true

func target_delay():return game_lag if section==1 else chosen_delay

func adjust_delay(d):
    if section==0 and elements.length()==2:return
    if section==1:game_lag=clampf(snappedf(d,.05),-20.,20.)
    else:chosen_delay=clampf(snappedf(d,.05),-80.,80.)
    queue_redraw()

func try_game():
    var rule=LEVELS[level]
    var data=launch(rule[2],game_lag,rule[1],300 if rule[2]<1. else 100)
    if data.is_empty():return false
    game=data
    attempt+=1
    tried=true
    var m=game.m.result
    var score=0. if m.internal_eV==null else -float(m.internal_eV)
    success=m.outcome==rule[3] and rule[4]<=score and score<=rule[5]
    if success:
        feedback="Получилось! Попытка № "+str(attempt)+"."
        feedback_color=SEA
        wins[level]=true
        if not checking and not movie_mode:
            var config=ConfigFile.new()
            for i in 3:config.set_value("passed",str(i),wins[i])
            if config.save(FILE_NAME)!=OK:notify("Победа останется только до закрытия.")
    else:
        feedback_color=SUN
        if m.outcome=="free":feedback="Атомы разошлись. Попробуй другую задержку."
        elif m.outcome=="pending":feedback="Пока нельзя подтвердить связь."
        elif m.outcome!=rule[3]:feedback="Связалась другая пара. Смени порядок ударов."
        elif score<rule[4]:feedback="Этой паре нужна более прочная связь."
        else:feedback="Слишком большая энергия связи."
    context(game.fs)
    return true

func select_wave(data,c,t):
    var saved_seed=seed_value
    seed_value=31
    var classical=launch(data.energy,data.delay,"HHH",data.fs,data.basis,data.distance)
    seed_value=saved_seed
    if classical.is_empty():return false
    section=2
    wave=data
    basis=data.basis
    overlay_index=c
    match_shot=classical
    selected_mode=-1
    view_range=0
    modes.reset(data)
    context(t)
    return true

func open_wave(j,t):
    var path=base.path_join("data/"+basis+"/"+SHOTS[j]+".axw")
    var z=rec.wave(path)
    if z.is_empty():
        notify("Запись квантового расчёта недоступна или повреждена.")
        return false
    return select_wave(z,j,t)

func transfer():
    var t=time_fs()
    var next=game if section==1 else match_shot
    if next.is_empty():return
    section=0
    set_lab(next,t)
    notify("Траектория перенесена. Пробел для просмотра, S для записи.")

func navigate(k):
    if k==section:return
    remaining=0.
    playing=false
    dragging=""
    if k==0 or k==4:
        if section==0 or section==4:refs[0]=clock
        if section==1:refs[1]=clock
        if section==2:refs[2]=clock
        section=k
        basis=lab.m.basis
        context(refs.get(0,33.))
        return
    if section!=3:refs[section]=clock
    match k:
        1:
            if game.is_empty() or game.m.basis!=basis:begin_game(0)
            else:
                section=1
                context(refs.get(1,0.))
        2:
            if wave.is_empty() or wave.basis!=basis:
                open_wave(1,88.)
            else:
                section=2
                context(refs.get(2,wave.fs))
        3:
            if not atlas.initialize(self,basis):
                notify("Таблица не найдена или содержит ошибки.")
                return
            section=3
            stage.reset()
            queue_redraw()

func new_name(prefix,ext):
    if DirAccess.make_dir_recursive_absolute(folder)!=OK:return ""
    var now=Time.get_datetime_string_from_system(false,true).replace(":","-")
    for i in 10000:
        var suffix="" if i==0 else "-"+str(i)
        var path=folder.path_join(prefix+" "+now+suffix+ext)
        if not FileAccess.file_exists(path) and not DirAccess.dir_exists_absolute(path):return path
    return ""

func save():
    if section>2:return false
    var path=new_name("Волна" if section==2 else "Удар",".axw" if section==2 else ".ax3")
    var file=FileAccess.open(path,FileAccess.WRITE) if path!="" else null
    if file==null:
        notify("Не удалось создать файл.")
        return false
    var data=wave.b if section==2 else shot().raw
    file.store_buffer(data)
    file.flush()
    var ok=file.get_error()==OK and file.get_length()==data.size()
    file.close()
    if not ok:
        notify("Не удалось сохранить все кадры.")
        return false
    saved=path
    notify("Запись сохранена    "+saved,6.)
    return true

func save_scene():
    if section>1 or not save():return false
    var path=saved.get_basename()+".glb"
    var lines=[]
    if FileAccess.file_exists(path):
        path=new_name("Ядра",".glb")
    if path=="" or OS.execute("python3",["-B",base.path_join("export3.py"),saved,path],lines,true)!=0 or not FileAccess.file_exists(path):
        notify("Не удалось создать сцену. "+"".join(lines).right(135))
        return false
    scene=path
    notify("Сохранены AX3 и анимация для 3D-редактора    "+path,6.)
    return true

func load_input(path):
    if DirAccess.dir_exists_absolute(path):
        for suffix in ["shot.ax3","motion.axw","incoming.axl"]:
            if FileAccess.file_exists(path.path_join(suffix)):
                path=path.path_join(suffix)
                break
    if path.to_lower().ends_with(".axl"):
        var data=ask(["--optical-input",path,"--basis",basis])
        if not data.is_empty():
            section=0
            set_lab(data,0.)
            return true
    if path.to_lower().ends_with(".ax3"):
        var data=ask(["--input",path])
        if not data.is_empty():
            section=0
            set_lab(data,0.)
            return true
    if path.to_lower().ends_with(".axw"):
        var z=rec.wave(path)
        if not z.is_empty():return select_wave(z,-1,z.fs)
    notify("Файл не прошёл проверку. Нужна запись AX3, AXL или AXW.")
    return false

func drop_files(paths):
    if not paths.is_empty():load_input(paths[0])

func browse():
    playing=false
    if picker==null:
        picker=FileDialog.new()
        picker.access=FileDialog.ACCESS_FILESYSTEM
        picker.file_mode=FileDialog.FILE_MODE_OPEN_FILE
        picker.add_filter("*.ax3,*.axw,*.axl","Столкновения")
        picker.file_selected.connect(load_input)
        add_child(picker)
    if DirAccess.dir_exists_absolute(folder):picker.current_dir=folder
    picker.popup_centered_ratio(.7)

func set_delay(value):
    var d=target_delay()
    adjust_delay(d+value*STEPS[increment])

func toggle():
    if section>2:return
    if not playing and clock>=fs-.01:seek(0.)
    playing=not playing
    queue_redraw()

func move_key(n):
    playing=false
    seek(time_fs()+n*time_step())

func execute(key):
    if key=="":return
    var name=key.get_slice(".",0)
    var id=key.get_slice(".",1).to_int()
    match name:
        "nav":navigate(id)
        "basis":swap_basis(BASIS[id])
        "go":
            if section==0:simulate()
            elif section==1:try_game()
            elif section==2:modes.start(self)
            elif section==3:atlas.open(self)
            elif section==4:
                if source_order<lab.m.captures.size():source_order+=1
                else:sources.action(self,"enter",0)
        "reset":
            if section==0:demo()
            elif section==1:begin_game(level)
            elif section==2:open_wave(1,88.)
            elif section==3:atlas.center(self)
            elif section==4:source_order=3 if lab.m.has("photons") else 0
        "back":flip()
        "extend":simulate(mini(2400,maxi(800,int(fs)*3)))
        "open":browse()
        "save":save()
        "scene":save_scene()
        "folder":
            if DirAccess.make_dir_recursive_absolute(folder)==OK and not checking:OS.shell_open(folder)
        "transfer":transfer()
        "step":move_key(id)
        "play":toggle()
        "home":seek(0.)
        "end":
            playing=false
            seek(fs)
        "rate":rate=(rate+1)%RATES.size()
        "level":begin_game(id)
        "hint":notify(LEVELS[level][7],9.)
        "view":
            if id==0 or density:
                material_view=id
                seek(clock)
        "focus":
            focus=id if focus!=id else -1
            paint()
        "contours":
            contours=not contours
            paint()
        "element":
            elements=ELEMENTS[id]
            if elements.length()==2:chosen_delay=0.
        "energy":chosen_energy=clampf(snappedf(chosen_energy+.025*id,.025),.05,2.50)
        "delay":set_delay(id)
        "increment":increment=(increment+1)%STEPS.size()
        "swap":adjust_delay(-target_delay())
        "zero":adjust_delay(0.)
        "curve":
            curve=(curve+1)%2
            controls.build_data(self,shot())
        _:
            if section==2:modes.action(self,name,id)
            if section==3:atlas.action(self,name,id)
            if section==4:sources.action(self,name,id)
    queue_redraw()

func drag(key,at):
    if key=="scrub" or key=="trajectory":
        playing=false
        var rect=PLOT if key=="trajectory" else SCRUB
        seek((at.x-rect.position.x)/rect.size.x*fs)
    elif key=="lags":
        controls.set_lag(self,at.x)
    elif key=="map":
        atlas.point(self,at)
    elif key=="energys":
        controls.set_energy(self,at.x)
    elif key=="wave_delay":
        modes.set_delay(self,at.x)
    queue_redraw()

func _input(event):
    if fatal!="" or (picker!=null and picker.visible):
        if fatal!="" and event is InputEventKey and event.pressed and event.keycode==KEY_ESCAPE:get_tree().quit(2)
        return
    if event is InputEventMouseMotion:
        cursor=event.position
        if dragging!="":drag(dragging,cursor)
        else:queue_redraw()
    elif event is InputEventMouseButton:
        cursor=event.position
        if not event.pressed:
            dragging=""
            return
        var key=hit(cursor)
        if event.button_index==MOUSE_BUTTON_LEFT:
            if key in ["scrub","trajectory","lags","map","energys","wave_delay"]:
                dragging=key
                drag(key,cursor)
                if event.double_click and key=="map":execute("go")
            else:execute(key)
        if event.button_index in [MOUSE_BUTTON_WHEEL_UP,MOUSE_BUTTON_WHEEL_DOWN]:
            var j=1 if event.button_index==MOUSE_BUTTON_WHEEL_UP else -1
            if key=="lags":set_delay(j)
            elif key=="energys":execute("energy."+str(j))
            elif section<3:
                if section==2 and stage.PLANE.has_point(cursor):
                    view_range=clampi(view_range+j,0,2)
                    paint()
                elif section<2 and stage.NUCLEI.has_point(cursor):
                    gain=clampf(gain+.03*j,-.35,.2)
                    paint()
                else:move_key(j)
    elif event is InputEventKey and event.pressed:
        var key=event.keycode
        if event.echo and not key in [KEY_LEFT,KEY_RIGHT,KEY_UP,KEY_DOWN]:return
        var n=-1 if key in [KEY_LEFT,KEY_DOWN] else 1
        match key:
            KEY_ESCAPE:get_tree().quit()
            KEY_TAB:navigate(posmod(section+(-1 if event.shift_pressed else 1),5))
            KEY_ENTER,KEY_KP_ENTER:execute("go")
            KEY_SPACE:toggle()
            KEY_S:execute("save")
            KEY_G:execute("scene")
            KEY_O:browse()
            KEY_Z:execute("reset")
            KEY_B:execute("basis."+str(1-BASIS.find(basis)))
            KEY_R:execute("back")
            KEY_H:
                if section==1:execute("hint")
            KEY_F:
                if section<2:execute("focus.0")
                elif section==2:execute("range."+str((view_range+1)%3))
            KEY_C:
                if section<2:execute("view."+str((material_view+1)%3))
                elif section==2:execute("both")
            KEY_LEFT,KEY_RIGHT:
                if section<3:move_key(n*(10 if event.shift_pressed else 1))
                elif section==3:atlas.advance(self,n,0)
                elif section==4:source_order=clampi(source_order+n,0,lab.m.atoms.length())
            KEY_UP,KEY_DOWN:
                if section==3:atlas.advance(self,0,-n)
                elif section<2:set_delay(n)
            KEY_HOME:
                if section<3:execute("home")
            KEY_END:
                if section<3:execute("end")
            KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8:
                var i=key-KEY_1
                if section==1 and i<3:begin_game(i)
                elif section==2:open_wave(i,time_fs())
                elif section==0 and i<6:execute("element."+str(i))
        queue_redraw()

func _process(dt):
    if remaining>0.:
        remaining-=dt
        if remaining<=0.:queue_redraw()
    if modes!=null and modes.job>0:modes.poll(self,dt)
    if playing and section<3:
        clock=minf(fs,clock+RATES[rate]*dt)
        if clock>=fs:playing=false
        if absi(roundi(clock/time_step())-roundi(time_fs()/time_step()))>0 or not playing:seek(clock)

func _notification(what):
    if what==NOTIFICATION_WM_CLOSE_REQUEST:get_tree().quit()

func title():
    for k in [2,1,0]:
        var v=Vector2(43,26+k*6)
        draw_colored_polygon(PackedVector2Array([v+Vector2(-17,0),v+Vector2(0,-8),v+Vector2(17,0),v+Vector2(0,8)]),[SEA,SUN,ICE][k])
    label(74,41,"AXIOM",23,WHITE,true)
    label(177,41,"/",21,DIM)
    label(204,41,"Третий атом",21,PALE,true)
    var x=390.
    for i in 5:
        var w=[155,98,94,86,99][i]
        button(Rect2(x,15,w,38),"Фотоны" if i==4 and lab.m.has("photons") else TITLES[i],"nav."+str(i),
            ["Классические ядра. Электронная энергия определяет силы в каждый момент.",
            "Управляй моментом столкновения. Три уровня с разными целями.",
            "Квантовое движение ядер на той же поверхности. Сравнение с классикой.",
            "Выбери энергию и задержку. Любую ячейку можно повторить.",
            "Как нейтральные атомы получены из протонов и электронов."][i],section==i,SEA,16)
        x+=w+7
    button(Rect2(992,15,99,38),"Открыть","open","O    Открыть запись AX3, AXL или AXW. Можно также перетащить в окно.")
    button(Rect2(1099,15,116,38),"Сохранить","save" if section<3 else "","S    Все кадры и параметры для повторного просмотра.")
    button(Rect2(1223,15,70,38),"GLB","scene" if section<2 else "","G    Сохранить AX3 и сцену с анимацией ядер.")
    button(Rect2(1301,15,115,38),"Мои опыты","folder","Открыть папку записей.")

func basis_row(x,y):
    for j in 2:
        button(Rect2(x+j*112,y,104,34),["cc-pVDZ","cc-pVTZ"][j],"basis."+str(j),
            "B    Изменить размер электронного базиса и повторить расчёт.",basis==BASIS[j],ICE,14)

func transport():
    box(Rect2(24,790,1392,60),PAPER,12,BORDER)
    button(Rect2(37,801,107,38),"Пауза" if playing else "Пуск","play","Пробел    Если достигнут конец, просмотр начнётся сначала.",false,SEA,17,true)
    button(Rect2(152,801,39,38),"‹","step.-1","←     Предыдущий кадр. С Shift на десять кадров назад.",false,ICE,26)
    button(Rect2(198,801,39,38),"›","step.1","→     Следующий кадр. С Shift на десять кадров вперёд.",false,ICE,26)
    var y=SCRUB.get_center().y
    var u=SCRUB.position.x
    var v=SCRUB.end.x
    var p=lerpf(u,v,time_fs()/fs)
    draw_line(Vector2(u,y),Vector2(v,y),BORDER,5.)
    draw_line(Vector2(u,y),Vector2(p,y),SEA,5.)
    if section<2 and shot().m.result.confirmed_fs!=null:
        var x=lerpf(u,v,shot().m.result.confirmed_fs/fs)
        draw_line(Vector2(x,y-11),Vector2(x,y+11),SUN,2.)
    draw_circle(Vector2(p,y),8.,WHITE)
    area(SCRUB,"scrub","Потяни, чтобы выбрать момент. Home и End переходят к началу и концу.")
    label(1177,826,fmt(time_fs(),2 if section==2 and wave.step<.5 else 1)+" / "+fmt(fs,0)+" фс",17,WHITE,true,.5,171.)
    button(Rect2(1270,801,133,38),fmt(RATES[rate],0)+" фс/с","rate","Скорость воспроизведения. Расчёт от неё не зависит.",true,PALE,15)

func _draw():
    begin_page()
    title()
    if fatal!="":
        label(720,440,fatal,24,ERROR,true,.5,1280.)
        return
    match section:
        0,1:controls.draw(self,shot())
        2:modes.draw(self)
        3:atlas.draw(self)
        4:sources.draw(self)
    if section<3:transport()
    var help=["Пробел   просмотр     ·     C   вид     ·     F   пара     ·     R   обратный опыт     ·     Z   исходный пример",
        "↑ ↓   задержка     ·     Enter   проверить     ·     H   подсказка     ·     1–3   уровень     ·     Пробел   повтор",
        "1–8   задержка     ·     C   классическая траектория     ·     F   масштаб     ·     Пробел   просмотр",
        "Стрелки   выбор     ·     Enter или двойной щелчок   повторить опыт     ·     B   базис",
        "← →   захват электронов     ·     Enter   перейти от подготовленных атомов к столкновению"][section]
    if modes.job>0:help=modes.status
    foot(help)
