extends "res://ink.gd"

const Cell=preload("res://cell.gd")
const SAMPLES=["free","5011/control","5011/after"]
const TITLES=["Без поля","5011 · Контроль","5011 · Два сдвига","Свой"]
const AREA=Rect2(35,181,904,523)
const SIDE=Rect2(966,96,448,744)
const VIEW=Vector2(674,390)
const EDGE=Color("213548")
const PHRASE="Щелчок   выбрать H₂        Мышь   вращать        Колесо   масштаб        ↑ ↓   номер        V   вакуум        H   вернуть вид"
const SCIENCE=[
    ["Вакуум","Те же камеры без стенок и сжатия","vacuum"],
    ["Все этапы 96 H₂","Сжатие, укладка и дифракция","layers"],
    ["Собрать с параметрами","Выбор поля, температуры и зерна","setup"],
    ["Нагрев","Две ячейки и новый опыт","heat"],
    ["Сверка с опытом","Пять температур и две сетки","table"],
    ["Давление","Две подготовки и переменный объём","isobar"],
    ["Отклик","Две копии и толчок при 16,5 K","response"],
    ["Самосборка 32 H₂","От свободных зарядов до эха","small"],
    ["Мастерская молекул","Состав, связи и колебания","studio"]]
const GAMES=[
    ["Выбить одну","Освободите одну H₂ и сохраните 95","escape"],
    ["Сдвиг 3D","Перестройте кристалл при 9 K","live"],
    ["Два хода в паре 5011","Цель — кубическая укладка","pair"],
    ["Перенос","Доставьте кристалл в цель","game"],
    ["Дифракция","Найдите пики и нагрейте образец","diffraction"],
    ["Импульс","Передайте толчок соседу","impulse"],
    ["Эхо","Измерьте путь волны в образце","echo"],
    ["Эхо при 16 K","Сравните ответ четырёх сред","echo16"],
    ["Запись 5011","Итоги сдвигов при 4,2 K","movie"]]

var base:=""
var testing:=false
var last_args:Array=[]
var cell
var model
var record
var sample:=0
var stage:=3
var selected:=21
var view:=0
var page:=0
var custom:=""
var near=[]
var yaw:=-3.73
var pitch:=.19
var zoom:=1.
var turning:=false
var drag:=false
var twin:=false
var down:=Vector2.ZERO
var moved:=false
var frames:={}
var dialog
var visible_ids:=[]
var processes:={}
var next_poll:=0.
var delay:=0.
var action_time:=-1.

func _ready():
    setup()
    model=load(base.path_join("desk/hydrogen.gd"))
    checking=testing
    cell=Cell.new()
    add_child(cell)
    cell.build(SEA,1 if "--fast" in OS.get_cmdline_args() else 2)
    cell.body.multimesh.mesh.material.roughness=.29
    get_window().files_dropped.connect(files)
    get_window().focus_exited.connect(func():drag=false;turning=false)
    if not choose(0,3):
        printerr(notice)
    queue_redraw()

func demo(id:int)->String:
    return base.path_join("sample/layers").path_join(SAMPLES[id]) if id<3 else custom

func choose(id:int,k:int,path:="")->bool:
    var dir=path if path!="" else demo(id)
    var key=dir+"/"+str(k)
    var scene=frames.get(key)
    if scene==null or id==3:
        scene=model.new()
        if not scene.populate(dir,k):
            notify(scene.message,5.)
            return false
        if id<3:frames[key]=scene
    record=scene
    sample=id
    if id==3:custom=dir
    stage=k
    if view==1 and k==0:view=0
    update_scene()
    return true

func mark(index:int):
    selected=posmod(index,96)
    update_scene()

func update_scene():
    if record==null:return
    near=record.distances(selected)
    record.origin=record.centers[selected] if view==2 else record.shift0
    cell.last_frame.clear()
    cell.update(record,0,2 if view==1 else 0,1,selected)
    visible_ids.clear()
    visible_ids.append(selected)
    for k in (12 if view==2 else 95):
        visible_ids.append(near[k][1])
    cell.picking_radius=[1.21,.32,.94][view]
    # Bring the selected peak and its twelve closest neighbours into
    # a common periodic image in the local view.
    var mm=cell.body.multimesh
    mm.visible_instance_count=visible_ids.size()
    for j in visible_ids.size():
        var i=visible_ids[j]
        var p=cell.centers[i]
        var tint=Color(.012,.47,.47).lerp(Color(.056,.86,.68),clampf(.52+p.y/22.,0.,1.))
        if view==2:tint=Color(.025,.43,.70).lerp(Color(.008,.7,.56),j/12.)
        if i==selected:tint=Color(1.,.345,.025)
        var r=cell.picking_radius*(1.12 if i==selected else 1.)
        mm.set_instance_transform(j,Transform3D(Basis.IDENTITY.scaled(Vector3.ONE*r),p))
        mm.set_instance_color(j,tint)
    orient()

func orient():
    if not record:return
    cell.orient(yaw,pitch,zoom*(1.92 if view==2 else 1.),false)
    queue_redraw()

func home():
    yaw=-3.73
    pitch=.19
    zoom=1.
    turning=false
    orient()

func project(id:int)->Vector2:
    return AREA.position+cell.project(cell.centers[id])*AREA.size/VIEW

func pick(at:Vector2)->int:
    var best=-1
    var z=INF
    for i in visible_ids:
        var radius=maxf(8.,cell.picking_radius*AREA.size.y/cell.camera.size*(1.12 if i==selected else 1.))
        var d=at.distance_to(project(i))
        if d<=radius:
            var front=-cell.camera.to_local(cell.centers[i]).z-sqrt(maxf(0.,radius*radius-d*d))*cell.camera.size/AREA.size.y
            if front<z:
                best=i
                z=front
    return best

func arguments(key:String)->Array:
    match key:
        "layers":return ["--layers",record.folder]
        "trace":return ["--trace96",record.folder,str(selected+1)]
        "vacuum":
            var folder=record.folder
            var args=["--vacuum"]
            if folder in [demo(1),demo(2)]:
                args.append(base.path_join("thermal/free/data/5011-cool.axu"))
            elif folder!=demo(0):
                args.append(folder)
            return args+["--molecule",str(selected+1)]
        "escape":return ["--vacuum","--game"]
        "echo16":return ["--echo16"]
        "move":return ["--response",record.source,"--molecule",str(selected+1)]
        "isobar":return ["--isobar"]
        "load":return ["--isobar",record.source,"--molecule",str(selected+1)]
        "warm":return ["--thermal",record.source]
        "fresh":return ["--layers-new"]
        "setup":return ["--layers-new","--configure"]
        "heat":return ["--thermal"]
        "table":return ["--thermal","--table"]
        "response":return ["--response"]
        "small":return ["--auto",base.path_join("sample/matter/connected")]
        "studio":return ["--studio"]
        "live":return ["--live96"]
        "pair":return ["--live96","--pair","5011"]
        "movie":return ["--gallery","--after"]
        "echo":return ["--echo",record.folder.path_join("medium.axv")]
        "game","diffraction","impulse":return ["--"+key]
    return []

func launch(args:Array):
    if args.is_empty():return
    turning=false
    last_args=args
    if testing:return
    var now=Time.get_ticks_msec()*.001
    if action_time>=0. and now-action_time<.7:return
    action_time=now
    var pid=OS.create_process(base.path_join("AXIOM"),PackedStringArray(args))
    if pid<=0:
        notify("Не удалось запустить AXIOM. Проверьте права на запуск.",5.)
        return
    processes[pid]=args[0]
    notify("Открываю в отдельном окне…",1.3)

func file_args(file:String)->Array:
    var name=file.get_file().to_lower()
    var folder=file.get_base_dir()
    match file.get_extension().to_lower():
        "axj","axt":
            if name!="monitor.axt":return ["--response",file]
        "axu","axy":return ["--vacuum",file]
        "axn":return ["--isobar",file]
        "axd":return ["--live96",file]
        "axk":return ["--motion",file]
        "axv":return ["--echo",file]
        "axr":return ["--thermal",file]
        "axq":return ["--open",file]
        "glb":return ["--gallery",file]
        "axtv":return ["--thermal",folder.path_join("run.csv")]
        "axp":
            if name in ["4k.axp","hot.axp"]:return ["--thermal",file]
            if FileAccess.file_exists(folder.path_join("plan.txt")):return ["--layers",folder]
    if name=="motion.csv" and FileAccess.file_exists(folder.path_join("motion.axy")):return ["--vacuum",folder.path_join("motion.axy")]
    if name=="isobar.csv":return ["--isobar",file]
    if name=="run.csv":return ["--thermal",file]
    if name=="plan.txt" or name=="history.csv":return ["--layers",folder]
    if name=="plan.json":return ["--auto",folder]
    if name=="summary.json" and folder.get_file()=="material":return ["--auto",folder.get_base_dir()]
    return []

func open_file(file:String):
    if file.is_empty():return
    var is_dir=DirAccess.dir_exists_absolute(file)
    var dir=file if is_dir else file.get_base_dir()
    var leaf=file.get_file().to_lower()
    if is_dir or leaf in ["4k.axp","hot.axp","quench.axp","quantum.axp","summary.json","plan.txt"]:
        if FileAccess.file_exists(dir.path_join("4K.axp")) and FileAccess.file_exists(dir.path_join("summary.json")):
            var s=["quench.axp","quantum.axp","hot.axp","4k.axp"].find(leaf)
            if choose(3,s if s>=0 else 3,dir):
                page=0
                home()
                notify("Открыт опыт   ·   "+dir.get_file(),3.)
            return
    if is_dir:
        for name in ["vacuum.axu","motion.axy","response.axj","isobar.axn","plan.txt","plan.json","continue.axr","run.csv"]:
            if FileAccess.file_exists(dir.path_join(name)):
                file=dir.path_join(name)
                break
    var args=file_args(file)
    if args.is_empty() or not FileAccess.file_exists(file):
        notify("Укажите запись AXIOM, сводку опыта или сцену GLB.",5.)
        return
    launch(args)

func files(list:PackedStringArray):
    if not list.is_empty():
        if dialog:dialog.hide()
        open_file(list[0])

func browse():
    turning=false
    if not dialog:
        dialog=FileDialog.new()
        dialog.access=FileDialog.ACCESS_FILESYSTEM
        dialog.file_mode=FileDialog.FILE_MODE_OPEN_ANY
        dialog.title="Выберите папку опыта или запись AXIOM"
        dialog.filters=PackedStringArray(["*.axp,*.axu,*.axy,*.axj,*.axn,*.axr,*.axt,*.axtv,*.axd,*.axk,*.axq,*.axv,*.glb,summary.json,plan.txt,plan.json,isobar.csv,run.csv;AXIOM"])
        dialog.file_selected.connect(open_file)
        dialog.dir_selected.connect(open_file)
        var path=OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS).path_join("AXIOM")
        if DirAccess.dir_exists_absolute(path):dialog.current_dir=path
        add_child(dialog)
    dialog.popup_centered_ratio(.73)

func _process(dt:float):
    if remaining>0.:
        remaining-=dt
        if remaining<=0.:queue_redraw()
    if turning:
        delay+=dt
        if delay>=.033:
            yaw+=.22*minf(delay,.08)
            delay=0.
            orient()
    if processes.size()>0:
        next_poll-=dt
        if next_poll<=0.:
            next_poll=.75
            for pid in processes.keys():
                if OS.is_process_running(pid):continue
                var rc=OS.get_process_exit_code(pid)
                if rc>0:
                    notify("Не удалось завершить "+processes[pid]+". Проверьте запись и установленные библиотеки.",6.)
                processes.erase(pid)

func header():
    draw_line(Vector2(0,74),Vector2(FULL.x,74),BORDER,1.)
    for k in [2,1,0]:
        var v=Vector2(49,31+k*6)
        draw_colored_polygon(PackedVector2Array([v+Vector2(-19,0),v+Vector2(0,-9),v+Vector2(19,0),v+Vector2(0,9)]),[SEA,SUN,ICE][k])
    label(82,46,"AXIOM",25,WHITE,true)
    label(195,45,"/",23,DIM)
    label(221,45,"Материя",23,PALE,true)
    var x=[470,623,811,942]
    for i in 3:
        var w=x[i+1]-x[i]
        var r=Rect2(x[i],6,w,68)
        var tone=SEA if page==i else WHITE if r.has_point(cursor) else PALE
        label(r.get_center().x,45,["Молекула","Лаборатория","Игры"][i],18,tone,page==i,.5)
        if i==page:
            draw_line(Vector2(x[i]+15,73),Vector2(x[i]+w-15,73),tone,3.)
        area(r,"tab"+str(i),["Выберите H₂ в образце или перейдите к её исходным зарядам.","Проведите собственный расчёт или откройте один из семи инструментов.","Пять игр на Vulkan и запись двух сдвигов."][i])
    button(Rect2(1055,16,130,42),"Открыть…","open","Открыть папку расчёта либо запись AXIOM. Файл можно также перетащить в окно.",false,ICE,16)
    button(Rect2(1197,16,217,42),"+   Собрать 96 H₂","fresh","Новый расчёт из 192 пар зарядов до 4,2 K в отдельном окне. Без поля, зерно 31. Несколько минут.",false,SEA,17,true)

func toggle(r:Rect2,s:String,id:String,tip:String,active:bool,px:=15):
    if active or r.has_point(cursor):
        box(r,LIGHT if active else Color("112338"),7)
    label(r.get_center().x,r.get_center().y+px*.35,s,px,SEA if active else PALE,active,.5,r.size.x-6.)
    area(r,id,tip)

func viewport():
    var panel=Rect2(24,96,926,744)
    box(panel,Color("0a1626"),15,EDGE)
    label(51,143,"Параводород",32,WHITE,true)
    var widths=[125,160,174,88]
    var count=4 if custom!="" else 3
    var x=925
    for i in range(count-1,-1,-1):
        x-=widths[i]
        toggle(Rect2(x,111,widths[i]-4,40),TITLES[i],"sample"+str(i),
        ["Сборка без направляющего поля из 24 камер.","Пара 5011 с временным полем в начале поиска. Без сдвигов.","Тот же образец с двумя сдвигами перед охлаждением.","Ваш собственный расчёт."][i],sample==i,15)
    draw_line(Vector2(51,167),Vector2(924,167),EDGE)
    var d=record.snap
    area(AREA,"orbit","Щелчок по H₂ выбирает её в образце. Тяните мышью, чтобы повернуть ячейку.")
    # Draw the cell in physical dimensions. Interior centres use the
    # transparent Vulkan viewport, never a pre-rendered picture.
    var p=cell.edges()
    if view!=2 and zoom<1.20:
        for i in 8:
            for j in [1,2,4]:
                var q=i^j
                if q>i:
                    var a=AREA.position+p[i]*AREA.size/VIEW
                    var b=AREA.position+p[q]*AREA.size/VIEW
                    if AREA.grow(3).has_point(a) and AREA.grow(3).has_point(b):
                        draw_line(a,b,Color("324e65"),1.,true)
    draw_texture_rect(cell.get_texture(),AREA,false)
    if zoom<=1.17:
        label(51,207,"ТЕМПЕРАТУРА",13,DIM,true)
        label(51,243,deg(record.temperature)+" K",27,SEA,true)
        if view==2:
            label(51,294,"СОСЕДИ",13,DIM,true)
            label(51,322,"12 из 95",19,WHITE,true)
            label(51,380,"РАССТОЯНИЯ",13,DIM,true)
            label(51,408,fmt(near[0][0],2)+"–"+fmt(near[11][0],2)+" Å",17,PALE,true)
        else:
            label(51,294,"ГПУ   /   ГЦК",13,DIM,true)
            label(51,322,"%d   /   %d"%[int(d.hcp),int(d.fcc)],20,WHITE,true)
            label(51,377,"УКЛАДКА",13,DIM,true)
            label(51,405,d.sequence if not "-" in d.sequence else "—",18,WHITE,true)
            if stage==3:
                label(51,461,"ПЛОТНОСТЬ",13,DIM,true)
                label(51,488,fmt(record.summary.density_kg_m3,2)+" кг/м³",17,PALE,true)
                area(Rect2(45,434,155,69),"density","По среднему объёму холодной ветки при целевом давлении в одну атмосферу.")
            area(Rect2(45,267,156,158),"structure","Число гексагональных и кубических окружений по центроидам. Буквы обозначают шесть слоёв.")
        label(921,207,"ТОЧЕК НА ПУТИ",13,DIM,true,1.)
        label(921,238,str(record.beads),21,WHITE,true,1.)
        var size=AREA.size.y*3./cell.camera.size
        var start=Vector2(914-size,661)
        draw_line(start,Vector2(914,661),PALE,2.)
        for off in [0.,size]:
            draw_line(start+Vector2(off,-4),start+Vector2(off,4),PALE,1.7)
        label(914.-size*.5,646,"3 Å",14,PALE,false,.5)
    var point=project(selected)
    var rr=maxf(13.,cell.picking_radius*AREA.size.y*1.35/cell.camera.size)
    if AREA.grow(-rr-2).has_point(point):
        draw_arc(point,rr,0,TAU,64,BASE,4.,true)
        draw_arc(point,rr,0,TAU,64,SUN,2.,true)
        var dir=-1. if point.x>AREA.get_center().x+180. else 1.
        var vert=1. if point.y<269. else -1.
        var offset=Vector2(dir,vert).normalized()
        var edge=point+offset*(rr+33.)
        edge.y=clampf(edge.y,201.,680.)
        var tip=edge+Vector2(dir*24.,0.)
        draw_polyline(PackedVector2Array([point+offset*rr,edge,tip]),SUN,1.75,true)
        var r=Rect2(tip-Vector2(68 if dir<0. else 0.,15),Vector2(68,30))
        box(r,BASE,7,SUN)
        label(r.get_center().x,r.position.y+21,"№ "+str(selected+1),16,SUN,true,.5)
    button(Rect2(51,638,118,36),"Стоп" if turning else "Вращать","spin","Включить или остановить поворот камеры.",turning)
    button(Rect2(179,638,106,36),"Вид   H","home","Вернуть исходный масштаб и угол.")
    draw_line(Vector2(51,710),Vector2(924,710),EDGE)
    label(51,747,"Вид",15,DIM,true)
    for i in 3:
        var action="mode"+str(i) if i!=1 or stage!=0 else ""
        button(Rect2(180+181*i,722,171,38),["Центроиды","Облако","12 соседей"][i],action,
            ["Один центр каждой молекулы.","Все точки замкнутых путей. У классической заготовки есть только центры.","Выбранная молекула и 12 ближайших центроидов с учётом периодических границ."][i],i==view,SEA,16)
    label(922,746,"96 H₂" if view!=2 else "13 H₂",16,WHITE,true,1.)
    label(51,801,"Снимок",15,DIM,true)
    var order=[0,1,3,2]
    for i in 4:
        var k=order[i]
        button(Rect2(180+181*i,776,171,39),["Старт   ·   9 K","21 K","Копия   ·   60 K","Итог   ·   4,2 K"][k],"stage"+str(k),
            ["Классическая заготовка до сдвигов.","Состояние при 21 K до разделения на ветки.","Горячая копия образца при 21 K.","Холодная ветка при целевом давлении 1 атм."][k],k==stage,ICE,16)

func lineage():
    var info=record.parents[selected]
    var active=stage==2 or stage==3
    label(996,137,"ВЫБРАННАЯ МОЛЕКУЛА",14,DIM,true)
    label(995,189,"H₂    № "+str(selected+1),35,SUN,true)
    button(Rect2(1283,148,46,43),"−","prev","Выбрать предыдущую молекулу.",false,ICE,21)
    button(Rect2(1338,148,46,43),"+","next","Выбрать следующую молекулу.",false,ICE,21)
    var x=996
    draw_line(Vector2(x,212),Vector2(1384,212),BORDER)
    for i in 3:
        var y=251+i*42
        label(x,y,["Камера","Протоны","Электроны"][i],17,PALE)
        label(1384,y,["%d   /   24"%info[0],"№ %d    и    № %d"%[info[1],info[2]],"№ %d    и    № %d"%[info[3],info[4]]][i],18,WHITE,true,1.)
    button(Rect2(995,363,389,49),"От захвата к молекуле   ↗","trace","Открыть историю двух ядер и электронов из исходной камеры. Нажмите Пробел.",false,SEA,18,true)
    label(x,465,"ОКРУЖЕНИЕ",14,DIM,true)
    label(x,503,"Ближайшая H₂",17,PALE)
    button(Rect2(1279,477,105,36),"№ "+str(near[0][1]+1)+"   →","neighbor","Перейти к ближайшей молекуле.",false,ICE,16)
    label(x,546,"Расстояние",17,PALE)
    label(1384,546,fmt(near[0][0],3)+" Å",18,WHITE,true,1.)
    label(x,587,"Радиус пути",17,PALE)
    label(1384,587,fmt(record.radii[selected],3)+" Å" if record.beads>1 else "—",18,WHITE,true,1.)
    area(Rect2(x,562,390,36),"radius","Среднеквадратичное расстояние от точек пути этой молекулы до её центроида.")
    draw_line(Vector2(x,618),Vector2(1384,618),BORDER)
    label(x,654,"ДЕЙСТВИЯ С ОБРАЗЦОМ" if active else "ДЛЯ НАГРЕВА ВЫБЕРИТЕ 4,2 ИЛИ 60 K",14,DIM,true)
    button(Rect2(995,679,188,51),"Нагреть   ↗","warm" if active else "","Выбрать температуру и объём для этого образца.",false,ICE,17)
    button(Rect2(1194,679,190,51),"Толкнуть H₂   ↗","move" if active else "","Перенести именно эту H₂ в опыт с контролем при заданной температуре.",false,SUN,17)
    button(Rect2(995,743,188,51),"Давление   ↗","load" if active else "","Задать температуру и давление. Взять эту ячейку и её объём. Клавиша D.",false,ICE,17)
    button(Rect2(1194,743,190,51),"Все этапы   ↗","layers","Рассмотреть все 96 молекул в лаборатории, включая путь к 4,2 K.",false,ICE,17)

func tools():
    var col=SEA if page==1 else SUN
    var items=SCIENCE if page==1 else GAMES
    label(994,143,"Лаборатория" if page==1 else "Игры и записи",26,WHITE,true)
    for i in items.size():
        var row=items[i]
        var h=72
        var rect=Rect2(984,169+h*i,410,h-6)
        var x=rect.position.x
        var y=rect.position.y
        if rect.has_point(cursor):box(rect,LIGHT,9)
        else:draw_line(Vector2(994,y-3),Vector2(1384,y-3),BORDER)
        label(x+12,y+27,"%02d"%(i+1),14,col,true)
        label(x+57,y+27,row[0],18,WHITE,true)
        label(x+57,y+53,row[1],15,PALE,false,0.,335.)
        label(x+390,y+31,"↗",19,col,true,1.)
        area(rect,row[2],"Открыть в отдельном окне   ·   "+row[0]+"   ·   "+row[1])

func _draw():
    begin_page()
    header()
    if record:
        viewport()
        box(SIDE,PAPER,15,EDGE)
        if page==0:lineage()
        else:tools()
    else:
        label(720,440,"Не удалось открыть встроенный образец.",26,ERROR,true,.5)
    foot(PHRASE)


func invoke(key:String):
    if key=="open":
        browse()
    elif key in ["tab0","tab1","tab2"]:
        page=int(key[-1])
    elif key.begins_with("stage"):
        choose(sample,int(key[-1]))
    elif key.begins_with("sample"):
        choose(int(key[-1]),stage)
    elif key.begins_with("mode"):
        var v=int(key[-1])
        if v==1 and stage==0:return
        view=v
        zoom=1.
        update_scene()
    else:
        match key:
            "spin":turning=not turning
            "home":home()
            "prev":mark(selected-1)
            "next":mark(selected+1)
            "neighbor":mark(near[0][1])
            "radius","density","structure","orbit","":pass
            _:
                if key in ["warm","move","load"] and stage!=2 and stage!=3:
                    notify("Выберите снимок при 4,2 или 60 K.")
                    return
                launch(arguments(key))
    queue_redraw()

func _input(e):
    if dialog and dialog.visible:return
    if not record:return
    if e is InputEventKey and e.pressed:
        if e.echo and not e.keycode in [KEY_UP,KEY_DOWN,KEY_LEFT,KEY_RIGHT]:return
        match e.keycode:
            KEY_LEFT,KEY_RIGHT:
                var order=[0,1,3,2]
                invoke("stage"+str(order[posmod(order.find(stage)+(1 if e.keycode==KEY_RIGHT else -1),4)]))
            KEY_UP:invoke("next")
            KEY_DOWN:invoke("prev")
            KEY_1,KEY_2,KEY_3:invoke("tab"+str(e.keycode-KEY_1))
            KEY_SPACE:invoke("spin")
            KEY_ENTER,KEY_KP_ENTER:invoke("trace")
            KEY_P:invoke("move")
            KEY_D:invoke("load")
            KEY_V:invoke("vacuum")
            KEY_H:invoke("home")
            KEY_C:invoke("mode0" if view!=0 else "mode1")
            KEY_F:invoke("mode0" if view==2 else "mode2")
            KEY_O:invoke("open")
            KEY_N:invoke("setup")
            KEY_ESCAPE:
                page=0
                invoke("mode0")
                home()
    elif e is InputEventMouseMotion:
        cursor=e.position
        if drag:
            moved=moved or e.position.distance_to(down)>4.
            if moved:
                yaw-=e.relative.x*.006
                pitch=clampf(pitch+e.relative.y*.006,-1.47,1.47)
                orient()
        queue_redraw()
    elif e is InputEventMouseButton:
        cursor=e.position
        if e.button_index==MOUSE_BUTTON_LEFT:
            if e.pressed:
                var key=hit(e.position)
                if key in ["orbit","structure","density"]:
                    drag=true
                    twin=e.double_click
                    moved=false
                    down=e.position
                    turning=false
                else:invoke(key)
            elif drag:
                drag=false
                if not moved:
                    var id=pick(e.position)
                    if id>=0:
                        page=0
                        mark(id)
                        if twin:invoke("trace")
        elif e.pressed and AREA.has_point(e.position):
            if e.button_index in [MOUSE_BUTTON_WHEEL_UP,MOUSE_BUTTON_WHEEL_DOWN]:
                zoom=clampf(zoom*(1.09 if e.button_index==MOUSE_BUTTON_WHEEL_UP else 1./1.09),.55,3.8)
                orient()
                get_viewport().set_input_as_handled()
        queue_redraw()
