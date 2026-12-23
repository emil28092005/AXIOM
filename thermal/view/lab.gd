extends "res://ink.gd"

const Response=preload("res://response.gd")
const Stats=preload("res://bench.gd")
const Worker=preload("res://worker.gd")
const Cell=preload("res://cell.gd")
const Record=preload("res://record.gd")
const Graph=preload("res://graph.gd")
const CHOICES=["T050","T084","T100","T127","T165","dense","restart"]
const TEMPS=["5","8,4","10","12,7","16,5","Плотный","Из 60 K"]
const VIEWS=[Rect2(29,166,674,390),Rect2(737,166,674,390)]
const TINTS=[SEA,SUN]
var cells:Array=[]
var stored:={}
var shown:Array=[]
var pair:=[3,4]
var graph=Graph.new()
var pulse=Response.new()
var section:=0
var catalog:="res://data"
var t:=3400
var relative:=true
var auto_play:=false
var elapsed:=0.
var mode:=0
var slice_id:=1
var chosen:=-1
var show_box:=true
var track:=false
var yaw:=1.40
var pitch:=.09
var zoom:=1.
var motion:=false
var scrub:=false
var dragging:=-1
var down:=Vector2.ZERO
var moved:=false
var fatal:=""
var scene_path:=""
var live=Worker.new()
var marks=Stats.new()
var chooser:FileDialog

func _ready():
    setup()
    live.initialize()
    get_tree().auto_accept_quit=false
    get_window().files_dropped.connect(drop_files)
    var args=OS.get_cmdline_user_args()
    var i=args.find("--catalog")
    if i>=0 and i+1<args.size():
        catalog=args[i+1]
    checking="--test" in args
    for tint in TINTS:
        var cell=Cell.new()
        add_child(cell)
        cell.build(tint,1 if "--fast" in args else 2)
        cells.append(cell)
    for k in pair:
        var result=read(k)
        if result==null:
            fatal="Не удалось загрузить исходные записи. "+notice
            return
        shown.append(result)
    t=span()
    i=args.find("--file")
    if "--response" in args:
        var m=args.find("--molecule")
        var id=int(args[m+1])-1 if m>=0 and m+1<args.size() else -1
        pulse.start(self,args[i+1] if i>=0 and i+1<args.size() else Response.BUILTIN,id)
    elif i>=0 and i+1<args.size():
        load_file(args[i+1])
    elif "--new" in args:
        new_run()
    elif "--table" in args:
        display_table()
    update()
    queue_redraw()

func read(k:int):
    if stored.has(k):
        return stored[k]
    if k<0 or k>=CHOICES.size():
        notify("Записи пока нет")
        return null
    var rec=Record.new()
    var name=CHOICES[k]+"-main-1"
    if not rec.open(catalog.path_join(name)):
        notify(rec.message+"   "+name)
        return null
    rec.chosen_name=CHOICES[k]
    stored[k]=rec
    return rec

func a():
    return shown[0]

func b():
    return shown[1]

func span()->int:
    return maxi(a().steps,b().steps)

func different_lengths()->bool:
    return a().final and b().final and a().steps!=b().steps

func normalized()->bool:
    return relative and different_lengths()

func step_for(rec,position:int)->int:
    if normalized():
        return 10*roundi(.1*position*rec.steps/span())
    return position

func change(arm:int,id:int):
    var rec=read(id)
    if not rec:
        return
    var at_end=t==span()
    auto_play=false
    pair[arm]=id
    shown[arm]=rec
    t=span() if at_end else mini(t,span())
    slice_id=mini(slice_id,planes())
    if not can_cloud():
        if mode==2:
            mode=0
        if graph.metric==3 and not (a().final and b().final):
            graph.metric=0
    update()

func planes()->int:
    return maxi(a().beads,b().beads)

func can_cloud()->bool:
    return a().final and b().final and t==span()

func home():
    yaw=1.40
    pitch=.09
    zoom=1.
    track=false
    motion=false
    update()

func update():
    if shown.size()!=2:
        return
    if section==3:
        pulse.update(self)
        return
    for i in 2:
        var rec=shown[i]
        var k=rec.nearest(step_for(rec,t))
        var s=1+int((slice_id-1)*rec.beads/float(planes())) if k==rec.trace.size()-1 and rec.final else 1
        var cell=cells[i]
        cell.update(rec,k,mode,s,chosen)
        cell.orient(yaw,pitch,zoom,track)
    queue_redraw()

func seek(step:int):
    live.following=false
    t=clampi(step,0,span())
    if not can_cloud() and mode==2:
        mode=0
    if t<span():
        slice_id=1
    update()

func play():
    live.following=false
    if mode==2:
        mode=0
    if graph.metric==3:
        graph.metric=0
    if not auto_play and t==span():
        seek(0)
    auto_play=not auto_play
    elapsed=0.
    update()

func choose_mode(index:int):
    if index==2 and (not a().final or not b().final):
        notify("Все срезы станут доступны после завершения обоих опытов.")
        return
    if index==2:
        auto_play=false
        t=span()
    mode=index
    slice_id=1
    update()

func step_slice(dx:int):
    if not (a().final and b().final):
        notify("До завершения расчёта доступен только первый срез.")
        return
    auto_play=false
    mode=1
    t=span()
    slice_id=posmod(slice_id-1+dx,planes())+1
    update()

func header():
    draw_line(Vector2(0,66),Vector2(FULL.x,66),BORDER,1.)
    brand()
    button(Rect2(316,14,131,38),"Сравнение","two","Повернуть обе ячейки вместе и сравнить ход выборки.",section==0,SEA,16)
    button(Rect2(456,14,172,38),"Сверка с опытом","table","Сопоставить результаты с нейтронными измерениями.",section==1,SEA,16)
    button(Rect2(637,14,105,38),"Отклик","response" if not live.busy() else "","Попробовать толчок справа. Время в фемтосекундах.",section==3,SUN,16)
    if live.busy():
        var status="Подготовка" if live.startup else ("Проход   "+str(live.monitor.last_sweep))
        button(Rect2(781,14,155,38),status,"follow","Следить за расчётом.",true,ICE)
    elif section==3:
        button(Rect2(750,14,186,38),"Два GLB","movie" if pulse.last()>0 else "","Сохранить обе анимации и запись AXJ (G).",false,SUN,16)
    elif section==0:
        var ready=b().final and t==span()
        var description="Выбранный срез" if mode==1 else "Центроиды 96 молекул"
        button(Rect2(750,14,186,38),"В 3D   ·   справа","export" if ready else "",description+" справа. Сохранить итог в GLB и открыть в галерее (G)." if ready else "Нажмите «Итог», чтобы сохранить правый образец.",false,SUN,16)
    if live.last_folder!="":
        button(Rect2(948,14,128,38),"В папку","folder","Открыть каталог последнего собственного опыта.")
    button(Rect2(1088,14,125,38),"Открыть…","open","Загрузить свой расчёт по файлу run.csv из его папки.",false,ICE,16)
    if section==3:
        button(Rect2(1225,14,191,38),"Сохранить AXJ","save","Сохранить обе траектории и текущее состояние для продолжения (S).",false,SEA,16,true)
        return
    button(Rect2(1225,14,191,38),"Управление" if live.busy() else ("Продолжить…" if live.pause_file!="" else "+   Новый опыт"),"new","Управление текущим опытом." if live.busy() else "Задать температуру и плотность нового образца.",false,SEA,16,true)

func cube(cell,top:Vector2):
    if not show_box or zoom>1.17 or track:
        return
    var corners=cell.edges()
    var bounds=Rect2(Vector2.ZERO,Cell.VIEW)
    for j in 8:
        for bit in [1,2,4]:
            if (j&bit)==0 and bounds.has_point(corners[j]) and bounds.has_point(corners[j+bit]):
                draw_line(top+corners[j],top+corners[j+bit],Color(.39,.60,.77,.41),1.25,true)

func pane(i:int):
    var rect=VIEWS[i]
    var x=rect.position.x-5
    var tint=TINTS[i]
    var rec=shown[i]
    var idx=rec.nearest(step_for(rec,t))
    var row=rec.trace[idx]
    var cell=cells[i]
    box(Rect2(x,82,684,508),PAPER,14,BORDER)
    var left=x+19
    label(left+1,115,"T, K",15,PALE,true)
    var px=left+49
    for j in 7:
        var w=[41,54,49,60,60,99,86][j]
        var message="Задать "+TEMPS[j]+" K и концентрацию из нейтронного опыта."
        if j==5:
            message="16,5 K при той же концентрации, что и при 12,7 K. Меняется только температура."
        if j==6:
            message="16,5 K после старта из горячего состояния при 60 K с тем же набором молекул."
        button(Rect2(px,95,w,31),TEMPS[j],"arm%d%d"%[i,j],message,pair[i]==j,tint,15)
        px+=w+8
    var self_key="arm%d7"%i if stored.has(7) else ""
    button(Rect2(px,95,84,31),"Свой",self_key,"Показать последний загруженный или рассчитанный образец.",pair[i]==7,tint,15)
    draw_line(Vector2(x+20,139),Vector2(x+664,139),BORDER,1.)
    label(left,173,deg(rec.temperature)+" K",25,tint,true)
    label(left+122,172,"n = "+fmt(rec.density,4)+" Å⁻³",17,PALE)
    var origin="Свой расчёт" if pair[i]==7 else ("Из 60 K" if pair[i]==6 else "Из 4,2 K")
    label(x+529,172,origin,15,DIM,false,1.)
    var bead_text=str(rec.beads)+" срезов"
    if mode==1:
        var ordinal=1+int((slice_id-1)*rec.beads/float(planes())) if can_cloud() else 1
        bead_text="Срез %d / %d"%[ordinal,rec.beads]
    label(x+662,172,bead_text,15,DIM,false,1.)
    for j in range(10,-1,-1):
        draw_circle(rect.get_center(),120.+j*7.,Color(tint,.0025))
    cube(cell,rect.position)
    draw_texture_rect(cell.get_texture(),rect,false)
    if zoom<=1.05 and not track:
        label(left,221,"Пик 006",14,DIM)
        label(left,250,fmt(row.i,3),23,tint,true)
        label(left,295,"ГПУ + ГЦК",14,DIM)
        label(left,323,"%d / 96"%(row.hcp+row.fcc),20,WHITE,true)
        label(left,367,"Слои",14,DIM)
        label(left,395,row.pattern if row.pattern!="------" else "—",17,PALE,true)
        var k=rect.end-Vector2(70,23)
        var r=3.*Cell.VIEW.y/cell.camera.size
        draw_line(k,k+Vector2(r,0),PALE,2.)
        for off in [0.,r]:
            draw_line(k+Vector2(off,-3),k+Vector2(off,3),PALE,2.)
        label(k.x+r*.5,k.y-10,"3 Å",14,PALE,false,.5)
    if chosen>=0:
        var center=cell.project(cell.centers[chosen])+rect.position
        var radius=maxf(13,cell.picking_radius*Cell.VIEW.y/cell.camera.size*1.35)
        if rect.grow(-radius-2).has_point(center):
            draw_arc(center,radius,0,TAU,56,WHITE,1.7,true)
    var energy=fmt(row.k,1)+" K"
    label(left,575,"K / kᵦ",15,DIM)
    label(left+65,575,energy,19,tint,true)
    if chosen>=0:
        label(x+317,575,"H₂   № "+str(chosen+1),16,WHITE,true,.5)
    elif rec.final:
        label(x+205,574,"Среднее",15,DIM)
        label(x+284,575,fmt(rec.means.k,2)+" K",18,WHITE,true)
    else:
        label(x+220,575,"Идёт расчёт",15,ICE,true)
    var right_text="Проход   "+str(row.at)
    if pair[i]==7:
        right_text+=" / "+str(rec.steps)
    else:
        right_text+="     ·     Повтор 1"
    label(x+661,575,right_text,15,PALE,false,1.)
    area(rect,"orbit"+str(i),"Мышь вращает обе ячейки. Колесо меняет масштаб. Щелчок отмечает молекулу, F приближает её.")

func controls():
    var title="Пауза" if auto_play else ("Повтор" if t>=span() else "Пуск")
    button(Rect2(24,819,129,38),title,"play","Пробел запускает или останавливает повтор расчёта.",false,SEA,16,true)
    button(Rect2(162,819,115,38),"В начало","first","Показать подготовку образца до прогрева.",false,ICE,15)
    button(Rect2(286,819,108,38),"Итог","last","Показать последний кадр.",false,ICE,15)
    button(Rect2(428,819,115,38),"Центры","centers","Среднее по всем точкам квантового пути каждой молекулы.",mode==0,ICE)
    button(Rect2(551,819,102,38),"Срез","bead","Один срез мнимого времени. В последнем кадре доступны все срезы.",mode==1,ICE)
    button(Rect2(661,819,125,38),"Облако","cloud","Показать все вычисленные точки путей последнего кадра.",mode==2,ICE)
    if mode==1:
        button(Rect2(804,819,42,38),"−","prev","Предыдущий срез последнего кадра.",false,ICE,18)
        label(910,844,"%d / %d"%[slice_id,planes()] if can_cloud() else "Срез 1",15,WHITE,true,.5)
        button(Rect2(979,819,42,38),"+","next","Следующий срез последнего кадра.",false,ICE,18)
    button(Rect2(1062,819,97,38),"Обзор","spin","Медленно вращать обе ячейки.",motion)
    button(Rect2(1168,819,94,38),"Ячейка","box","Показать границы периодической ячейки.",show_box)
    button(Rect2(1271,819,145,38),"Сбросить вид","home","Вернуть исходную камеру и масштаб.",false,ICE)

func _draw():
    begin_page()
    if fatal!="":
        brand()
        label(720,455,fatal,22,ERROR,true,.5,1300.)
        return
    header()
    if section==3:
        pulse.panel.draw(self,pulse)
        return
    if section==2:
        live.draw(self)
        return
    if section==1:
        marks.draw(self)
        return
    pane(0)
    pane(1)
    graph.draw(self)
    controls()
    foot("Шаги Монте-Карло показывают ход выборки.    Пробел  пауза    ← →  кадр    ↑ ↓  срез    F  фокус    H  вид")

func invoke(key:String):
    if key=="response":
        if section!=3:
            if pulse.world and b().folder==pulse.linked:
                pulse.activate(self)
            elif b().final:
                pulse.start(self,b().folder.path_join("last.axt"),chosen)
            else:
                notify("Выберите готовый опыт в правом окне.")
        return
    if section==3:
        if key in ["table","two","open"]:
            pulse.finish(self)
            if key!="open":
                section=0
                track=false
                home()
        elif key!="folder":
            pulse.control(self,key)
            return
    if key in ["follow","folder"] or (section==2 and not key in ["table","open","new","two"]):
        live.control(self,key)
        return
    if section==1 and not key in ["table","open","new","two"]:
        marks.press(self,key)
        return
    if key.begins_with("arm"):
        change(int(key[3]),int(key[4]))
        return
    if key.begins_with("chart"):
        graph.metric=int(key[5])
        queue_redraw()
        return
    match key:
        "axis":
            relative=not relative
            update()
        "play":play()
        "first":
            auto_play=false
            seek(0)
        "last":
            auto_play=false
            seek(span())
        "home":home()
        "centers":choose_mode(0)
        "bead":choose_mode(1)
        "cloud":choose_mode(2)
        "next":step_slice(1)
        "prev":step_slice(-1)
        "spin":motion=not motion
        "box":show_box=not show_box
        "two":section=0
        "open":open_dialog()
        "export":save_scene()
        "new":new_run()
        "table":display_table()
    queue_redraw()

func save_scene():
    if section!=0 or live.busy() or not b().final or t!=span():
        notify("Выберите «Итог» и завершённый образец в правом окне.")
        return
    var folder=ProjectSettings.globalize_path(b().folder)
    if not FileAccess.file_exists(folder.path_join("parents.csv")):
        notify("Нет parents.csv. Для сцены с происхождением частиц нужен образец с этой таблицей.",6.)
        return
    var exporter=OS.get_environment("AXIOM_THERMAL_EXPORTER")
    var viewer=OS.get_environment("AXIOM_THERMAL_GALLERY")
    if exporter.is_empty():
        exporter=ProjectSettings.globalize_path("res://../../layers/glb96.py")
    var root=live.destination.path_join("Scenes")
    if DirAccess.make_dir_recursive_absolute(root)!=OK or not FileAccess.file_exists(exporter):
        notify("Проверьте папку вывода и наличие layers/glb96.py.",6.)
        return
    var plane=int(cells[1].last_frame[3]) if mode==1 else 0
    var tag="slice-%d"%plane if plane else "centres"
    var name="Heat-%.1fK-%.4f-%s-%d-%d.glb"%[b().temperature,b().density,tag,OS.get_process_id(),Time.get_ticks_msec()]
    var target=root.path_join(name)
    var lines=[]
    var status=OS.execute("python3",["-B",exporter,folder,target,"--stage","NVT","--slice",str(plane)],lines,true)
    if status!=0 or not FileAccess.file_exists(target):
        notify("Не удалось создать сцену. "+(" ".join(lines).strip_edges().left(91) if lines else "Проверьте Python 3 и папку опыта."),7.)
        return
    scene_path=target
    live.last_folder=root
    var opened=false
    if not checking and FileAccess.file_exists(viewer):
        opened=OS.create_process(viewer,["--gallery",target])>0
    notify(("Открываю в 3D. " if opened else "Сцена сохранена. ")+name+"    ·    «В папку»",7.)
    queue_redraw()

func new_run():
    live.form(self)

func display_table():
    if section==1:
        marks.method=false
        section=0
        queue_redraw()
        return
    if not marks.read(catalog.path_join("results.json")):
        notify("Пока нет полных исходных таблиц для сравнения.")
        return
    section=1
    motion=false
    auto_play=false
    queue_redraw()

func open_dialog():
    choose_file(false)

func open_source():
    choose_file(true)

func choose_file(source:bool):
    if chooser:
        chooser.queue_free()
    chooser=FileDialog.new()
    chooser.access=FileDialog.ACCESS_FILESYSTEM
    chooser.file_mode=FileDialog.FILE_MODE_OPEN_FILE
    chooser.title="Начальное состояние   ·   4K.axp или hot.axp" if source else "Открыть опыт   ·   run.csv или continue.axr"
    if section==3:
        chooser.title="Продолжить движение   ·   AXJ, AXN, AXT, AXP"
        chooser.filters=PackedStringArray(["*.axj,*.axn,*.axt,*.axp ; Отклик"])
    elif source:
        chooser.filters=PackedStringArray(["*.axp ; Квантовые пути 96 молекул"])
    else:
        chooser.filters=PackedStringArray(["*.axj,*.axn,*.csv,*.axr,*.axtv,*.axt ; Записи AXIOM","*.axp ; Новая серия из молекул"])
    var root=live.samples if source else live.destination
    if live.last_folder!="" and not source:
        root=live.last_folder
    if DirAccess.dir_exists_absolute(root):
        chooser.current_dir=root
    add_child(chooser)
    chooser.file_selected.connect(load_file)
    chooser.popup_centered_ratio(.72)
    auto_play=false
    motion=false

func imported(rec,side:int,follow:bool):
    stored[7]=rec
    section=0
    auto_play=false
    pair[side]=7
    shown[side]=rec
    graph.metric=0
    mode=0
    slice_id=1
    chosen=-1
    t=span() if rec.final else maxi(0,rec.last_sweep)
    live.following=follow
    home()

func load_file(path:String):
    if path.get_extension().to_lower() in ["axj","axn"] or (DirAccess.dir_exists_absolute(path) and FileAccess.file_exists(path.path_join("response.axj"))) or (section==3 and (path.get_extension().to_lower() in ["axp","axt"] or DirAccess.dir_exists_absolute(path))):
        pulse.start(self,path)
        return
    if section==3:
        pulse.finish(self)
    if DirAccess.dir_exists_absolute(path):
        path=path.path_join("run.csv" if FileAccess.file_exists(path.path_join("run.csv")) else "continue.axr")
    match path.get_extension().to_lower():
        "axp":
            live.set_source(self,path)
        "axr":
            live.show_pause(self,path)
        "csv","axt","axtv":
            var rec=Record.new()
            if rec.open(path.get_base_dir()):
                live.last_folder=rec.folder
                rec.chosen_name="custom"
                imported(rec,1,false)
                notify("Открыт расчёт   "+rec.folder.get_file())
            else:
                notify(rec.message,5.)
        _:
            notify("Для просмотра выберите run.csv, для продолжения — continue.axr.")

func drop_files(files):
    if files.size()==1:
        load_file(files[0])
    else:
        notify("Перетащите один файл или папку.")

func _notification(what):
    if what==NOTIFICATION_WM_CLOSE_REQUEST:
        if pulse.world:
            pulse.finish(self)
            if pulse.dirty and not pulse.save(self):
                var warning=ConfirmationDialog.new()
                warning.title="Не удалось сохранить запись"
                warning.dialog_text="Закрыть окно без сохранения последних изменений?"
                warning.ok_button_text="Закрыть"
                warning.cancel_button_text="Вернуться"
                add_child(warning)
                warning.confirmed.connect(func():live.close(self))
                warning.canceled.connect(warning.queue_free)
                warning.popup_centered()
                return
        live.close(self)

func _process(delta):
    if fatal!="" or shown.size()!=2:
        return
    live.process(self,delta)
    if section==3:
        pulse.tick(self,delta)
    if remaining>0.:
        remaining-=delta
        if remaining<=0.:
            notice=""
            queue_redraw()
    if auto_play:
        elapsed+=delta*22.
        if elapsed>=1.:
            var count=mini(5,int(elapsed))
            elapsed-=floorf(elapsed)
            if t+10*count>=span():
                auto_play=false
            seek(t+10*count)
    if motion and dragging<0:
        yaw+=.36*delta
        update()

func focus_chosen():
    if chosen<0:
        notify("Щёлкните на молекуле, чтобы отметить её в обеих ячейках.")
        return
    track=not track
    zoom=2.2 if track else 1.
    update()

func _input(event):
    if fatal!="" or shown.size()!=2:
        return
    if chooser and chooser.visible:
        return
    if event is InputEventKey and event.pressed:
        var k=event.keycode
        if section==3:
            pulse.key(self,k,event.shift_pressed,event.echo)
            return
        if section==2:
            if k==KEY_ESCAPE:
                section=0
                queue_redraw()
            elif k in [KEY_ENTER,KEY_KP_ENTER] and not event.echo:
                invoke("follow" if live.busy() else "start")
            return
        if section==1 and not k in [KEY_N,KEY_O,KEY_TAB]:
            if k==KEY_ESCAPE:
                if marks.method:
                    marks.method=false
                else:
                    section=0
            elif k in [KEY_LEFT,KEY_RIGHT]:
                marks.selection=posmod(marks.selection+(1 if k==KEY_RIGHT else -1),5 if marks.energy else 4)
            queue_redraw()
            return
        if event.echo and not k in [KEY_LEFT,KEY_RIGHT,KEY_DOWN,KEY_UP]:
            return
        if k>=KEY_1 and k<=KEY_7:
            change(0 if event.shift_pressed else 1,k-KEY_1)
            return
        match k:
            KEY_SPACE:play()
            KEY_LEFT,KEY_RIGHT:
                auto_play=false
                seek(t+(100 if event.shift_pressed else 10)*(1 if k==KEY_RIGHT else -1))
            KEY_UP,KEY_DOWN:step_slice(1 if k==KEY_UP else -1)
            KEY_HOME:invoke("first")
            KEY_END:invoke("last")
            KEY_C:invoke("cloud" if mode!=2 else "centers")
            KEY_B:invoke("box")
            KEY_H:home()
            KEY_F:focus_chosen()
            KEY_G:save_scene()
            KEY_R:invoke("spin")
            KEY_P:invoke("response")
            KEY_N:new_run()
            KEY_O:open_dialog()
            KEY_TAB:display_table()
            KEY_ESCAPE:
                chosen=-1
                home()
        return
    if not event is InputEventMouse:
        return
    cursor=event.position
    if event is InputEventMouseMotion:
        if live.slider!="" and section==2:
            live.slide(self,cursor.x)
        elif dragging>=0:
            if down.distance_to(cursor)>3.:
                moved=true
            if moved:
                yaw-=event.relative.x*.008
                pitch=clampf(pitch+event.relative.y*.008,-1.49,1.49)
                update()
        elif scrub:
            if section==3:
                pulse.seek(self,pulse.panel.place(pulse,cursor.x))
            else:
                seek(graph.place(self,cursor.x))
        queue_redraw()
        return
    if event is InputEventMouseButton:
        var key=hit(cursor)
        if event.button_index in [MOUSE_BUTTON_WHEEL_UP,MOUSE_BUTTON_WHEEL_DOWN] and event.pressed:
            if key.begins_with("orbit"):
                zoom=clampf(zoom*(1.12 if event.button_index==MOUSE_BUTTON_WHEEL_UP else 1./1.12),.6,4.)
                update()
            return
        if event.button_index!=MOUSE_BUTTON_LEFT:
            return
        if not event.pressed:
            if dragging>=0 and not moved and cursor.distance_to(down)<=3.:
                if section==3:
                    pulse.select_molecule(self,cells[dragging].pick(cursor-pulse.panel.views[dragging].position))
                else:
                    chosen=cells[dragging].pick(cursor-VIEWS[dragging].position)
                    if track and chosen<0:
                        track=false
                        zoom=1.
                    update()
            dragging=-1
            live.slider=""
            scrub=false
            return
        if section==2 and key in ["temp","density"]:
            live.slider=key
            live.slide(self,cursor.x)
        elif key.begins_with("orbit"):
            dragging=int(key[-1])
            down=cursor
            motion=false
            moved=false
        elif key=="timeline":
            scrub=true
            pulse.seek(self,pulse.panel.place(pulse,cursor.x))
        elif key=="scrub":
            scrub=true
            auto_play=false
            seek(graph.place(self,cursor.x))
        elif key!="":
            invoke(key)
