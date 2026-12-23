extends Control

const Stage=preload("res://stage.gd")
const Live=preload("res://live.gd")
const Panel96=preload("res://live_panel.gd")
const Series=preload("res://series.gd")
var series=Series.new()
var with_series=false
var in_movie=false
var worlds={}
var active_key="base"
var live
var available=false
var motion_dialog:FileDialog
var source_override=""
const NAMES=["Ядра","Сжатие","Сдвиг 90°","Сдвиг 150°","Без поля","С полем","Срез"]
const FILES=["atoms","compression","right","left","open","guided","slice"]
const WHITE=Color("f1f6fc")
const INK=Color("07101b")
const BOARD=Color("0c1827")
const LINE=Color("243950")
const SOFT=Color("92abc8")
const TEAL=Color("5ce4cf")
const ORANGE=Color("ffb762")
const BLUE=Color("83aaf4")
const FILL=Color("16263a")
const VIEW=Rect2(0,66,940,644)
const TRACK=Rect2(166,739,558,36)
const SPEEDS=[.25,.5,1.,2.,4.]
var stage=Stage.new()
var font: Font
var bold: FontVariation
var current=5
var actions=[]
var mouse=Vector2(-30,-30)
var dragging=false
var initial=Vector2.ZERO
var scrubbing=false
var hover_id=-1
var dialog: FileDialog
var banner=""
var timer=0.
var status=""
var file_title=""
var continue_after=false
var capture_path=""
var testing=false

func _ready():
    font=ThemeDB.fallback_font
    bold=FontVariation.new()
    bold.base_font=font
    bold.variation_embolden=.62
    add_child(stage)
    stage.initialize()
    get_window().files_dropped.connect(drop_files)
    available=Live.available()
    with_series=series.initialize()
    var args=OS.get_cmdline_user_args()
    var i=args.find("--capture")
    if i>=0 and i+1<args.size():
        capture_path=args[i+1]
    testing="--demo-test" in args
    i=args.find("--source")
    if i>=0 and i+1<args.size():
        source_override=args[i+1]
        active_key="external"
    i=args.find("--pair")
    if i>=0:
        if not with_series or i+1>=args.size() or int(args[i+1])<5001 or int(args[i+1])>5012:
            printerr("Выберите номер пары 5001–5012")
            get_tree().quit(4)
            return
        series.pair=int(args[i+1])-5000
    i=args.find("--file")
    if i<0 or i+1>=args.size() or not load_file(args[i+1],-1):
        if not open_tab(4 if args.has("--free") else 5):
            printerr("Missing gallery data")
            get_tree().quit(4)
            return
    if "--after" in args:
        if not with_series or not series.show_result(self,true):
            printerr("Не удалось открыть опыт 5011")
            get_tree().quit(4)
            return
    if "--live" in args or source_override:
        var key=active_key
        if args.has("--pair") and source_override.is_empty():
            var row=series.current()
            if row.layers9=="------":
                announce("При 9 K нет шести слоёв. Попробуйте другую ветку.")
                printerr(banner)
                if DisplayServer.get_name()=="headless":
                    get_tree().quit(5)
                return
            key=series.original().name
        if not open_live(key):
            printerr(banner)
            if DisplayServer.get_name()=="headless":
                get_tree().quit(6)
            return
        print("AXIOM live   ",active_key,"   ",live.frame.sequence,"   ",live.frame.time_fs," fs")
        var k=args.find("--restore")
        if live_now() and k>=0 and args.size()>k+1:
            restore(args[k+1])
    if testing or not capture_path.is_empty():
        call_deferred("_demo")

func live_now():
    return current==7 and live!=null

func announce(text):
    banner=text
    timer=5.

func show_pair():
    return with_series and current>=4 and current<=6

func open_live(key:String=""):
    if not available:
        announce("Для живого опыта нужна сборка AXIOM под Linux")
        return false
    if key.is_empty():
        key=active_key
    if live_now() and key==active_key:
        stage.select(-1)
        return true
    var next_game=worlds.get(key)
    if not next_game:
        var source=Live.defaults()
        var seed=42
        if key=="external":
            source=source_override
            seed=0 if FileAccess.file_exists(source.path_join("drive.axd")) else 42
        elif key!="base":
            if not with_series or key!=series.original().name:
                return false
            source=series.start_path(series.original())
        next_game=Live.new()
        if not next_game.create(source,seed):
            announce(next_game.error)
            return false
        if key not in ["base","external"]:
            if next_game.frame.sequence!=series.original().layers9:
                announce("Проверьте исходную укладку")
                return false
            if next_game.frame.fcc<96 and (next_game.frame.hcp==96 or next_game.frame.hcp<next_game.frame.fcc):
                next_game.goal=1
    if not stage.open_glb("res://clips/right.glb"):
        announce("Не удалось открыть геометрию молекул")
        return false
    if live:
        live.stage=null
        if live.active():
            live.paused=true
    active_key=key
    worlds[key]=next_game
    live=next_game
    live.attach(stage)
    current=7
    in_movie=false
    stage.select(-1)
    dragging=false
    scrubbing=false
    hover_id=-1
    timer=0.
    return true

func live_caption():
    if active_key=="base":
        return "Учебная заготовка"
    if active_key=="external":
        return source_override.get_file()
    var ids=active_key.split("-")
    var label="Пример" if ids[0]=="20261223" else "Пара "+ids[0]
    return label+"   ·   "+("без поля" if ids[1]=="0" else "поле 24 K")

func back_to_sample():
    if active_key in ["base","external"]:
        open_tab(5)
        return
    var tags=active_key.split("-")
    var target=0 if tags[0]=="20261223" else int(tags[0])-5000
    var side=int(tags[1]=="24")
    series.read(self,4+side,target,side)

func hint():
    var degrees="90°" if live.goal==0 else "150°"
    if active_key=="base":
        announce("Опыт 42   ·   от начала [Home],  слой 2,  "+degrees+",  0,40 эВ/Å²")
        return
    var values=series.choices.get(active_key,{}).get("hcp" if live.goal==0 else "fcc",[])
    if not values.is_empty():
        var instruction=""
        for step in values:
            instruction+=("   →   " if instruction else "")+"слой %d, %d°"%step
        announce("Сначала Home   ·   0,40 эВ/Å²   ·   "+instruction)
    else:
        announce("Попробуйте сдвинуть слой, у которого одинаковые соседи.")

func has_laboratory():
    return FileAccess.file_exists(ProjectSettings.globalize_path("res://../../AXIOM").simplify_path())

func checkpoint():
    if live.active():
        live.paused=true
    var path=live.output_path(".axd")
    if live.checkpoint(path):
        announce("Сохранено в AXIOM   ·   "+path.get_file())
        print("AXD   ",path)
    else:
        announce(live.error)

func new_branch():
    var path=live.output_path("")
    if not live.branch(path):
        announce(live.error)
        return
    print("New AXIOM branch   ",path)
    if has_laboratory():
        var exe=ProjectSettings.globalize_path("res://../../AXIOM").simplify_path()
        if OS.create_process(exe,["--layers",path])>0:
            announce("В лаборатории нажмите «Продолжить»")
            return
    announce("Опыт в папке AXIOM   ·   "+path.get_file())

func restore(path):
    if live_now() and live.restore(path):
        announce("Открыто   ·   "+path.get_file())
    else:
        announce(live.error if live else "Откройте «Свой сдвиг»")

func browse_motion():
    if not live_now():
        return
    if live.active():
        live.paused=true
    if not motion_dialog:
        motion_dialog=FileDialog.new()
        motion_dialog.file_mode=FileDialog.FILE_MODE_OPEN_FILE
        motion_dialog.access=FileDialog.ACCESS_FILESYSTEM
        motion_dialog.add_filter("*.axd","AXIOM")
        motion_dialog.title="Открыть сдвиг из той же заготовки"
        motion_dialog.current_dir=live.output_path("").get_base_dir()
        motion_dialog.file_selected.connect(restore)
        add_child(motion_dialog)
    motion_dialog.popup_centered_ratio(.8)

func adjustment(cmd):
    var values=cmd.split(":")
    if values[0]=="goal":
        live.goal=int(values[1])
    else:
        live.settings(values[0],int(values[1]))
    queue_redraw()

func show_reference():
    if live_now() and active_key=="5011-24" or in_movie:
        if series.show_result(self,true):
            announce("Запись 5011   ·   слой 1, 90°   →   слой 5, −90°")
    elif show_pair() and series.reference_pair():
        series.show_result(self,not series.shifted)

func live_keys(key):
    match key:
        KEY_Z: apply("undo96")
        KEY_S: checkpoint()
        KEY_O: browse_motion()
        KEY_K: new_branch()
        KEY_H: hint()
        KEY_R, KEY_N, KEY_HOME:
            var seed=live.current_seed
            if key==KEY_HOME:
                seed=42
            if key==KEY_N:
                seed=1+posmod(seed,2147483646)
            if live.create(live.directory,seed):
                live.attach(stage)
                stage.select(-1)
                if key==KEY_N:
                    announce("Новые начальные скорости   ·   опыт "+str(seed))
        KEY_LEFT,KEY_RIGHT:
            var i=live.ANGLES.find(live.angle)+(1 if key==KEY_LEFT else -1)
            live.settings("angle",live.ANGLES[posmod(i,6)])
        _: return false
    return true

func open_tab(index:int) -> bool:
    if index==7:
        return open_live()
    if with_series and index>=4:
        return series.read(self,index,series.pair,series.branch if index==6 else index-4,
            series.shifted and index!=4)
    return load_file("res://clips/"+FILES[index]+".glb",index)

func load_file(path:String,index: int=-1) -> bool:
    if path.get_extension().to_lower()!="glb" or not stage.open_glb(path):
        banner="Этот файл не похож на GLB из AXIOM"
        timer=4.
        return false
    if live:
        live.stage=null
        if live.active():
            live.paused=true
    timer=0.
    current=index
    in_movie=false
    file_title=path.get_file()
    dragging=false
    scrubbing=false
    hover_id=-1
    queue_redraw()
    return true

func drop_files(names):
    if names.size():
        if names[0].get_extension().to_lower()=="axd":
            if open_live():
                restore(names[0])
        else:
            load_file(names[0])

func browse():
    stage.playing=false
    if live_now() and live.active():
        live.paused=true
    if dialog==null:
        dialog=FileDialog.new()
        dialog.file_mode=FileDialog.FILE_MODE_OPEN_FILE
        dialog.access=FileDialog.ACCESS_FILESYSTEM
        dialog.add_filter("*.glb","AXIOM")
        dialog.title="Выберите сцену AXIOM"
        var initial_dir=OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS).path_join("AXIOM")
        if DirAccess.dir_exists_absolute(initial_dir):
            dialog.current_dir=initial_dir
        add_child(dialog)
        dialog.file_selected.connect(load_file)
    dialog.popup_centered_ratio(.8)

func _process(delta):
    if stage.model==null:
        return
    if not testing and capture_path.is_empty():
        if live_now():
            live.update(minf(delta,.15))
            if live.error:
                announce(live.error)
                live.error=""
        stage.update_motion(minf(delta,.15))
    if timer>0.:
        timer-=delta
    queue_redraw()

func t(x:float,y:float,s:String,px:int=16,c:Color=WHITE,heavy=false,w=-1,align=HORIZONTAL_ALIGNMENT_LEFT):
    draw_string(bold if heavy else font,Vector2(x,y),s,align,w,px,c)

func right(x:float,y:float,s:String,px=16,c=WHITE,heavy=false,w=200):
    t(x-w,y,s,px,c,heavy,w,HORIZONTAL_ALIGNMENT_RIGHT)

func tile(r:Rect2,c:Color,radius:int=9,edge=Color.TRANSPARENT):
    var style=StyleBoxFlat.new()
    style.bg_color=c
    style.set_corner_radius_all(radius)
    if edge.a>0:
        style.set_border_width_all(1)
        style.border_color=edge
    draw_style_box(style,r)

func button(r:Rect2,s:String,cmd:String,active=false,main=false,px=15):
    var over=r.has_point(mouse)
    var bg=Color("143f42") if active else FILL
    var edge=Color("2d9e91") if active else LINE
    var fg=TEAL if active else WHITE
    if main:
        bg=TEAL
        fg=INK
        edge=bg
    tile(r,bg.lightened(.11) if over else bg,8,TEAL if over else edge)
    t(r.position.x,r.get_center().y+.35*px,s,px,fg,main or active,r.size.x,HORIZONTAL_ALIGNMENT_CENTER)
    actions.append([r,cmd])

func number(x:float,digits:int=2):
    return String.num(x,digits).pad_decimals(digits).replace(".",",")

func draw_header():
    draw_rect(Rect2(0,0,1320,66),Color("0a1422"))
    draw_line(Vector2(0,65),Vector2(1320,65),LINE)
    for i in 3:
        var p=Vector2(38,40-i*7)
        var v=Vector2(15,0)
        var u=Vector2(0,7.5)
        draw_colored_polygon(PackedVector2Array([p-v,p-u,p+v,p+u]),[BLUE,ORANGE,TEAL][i])
    t(65,40,"AXIOM",20,WHITE,true)
    t(150,39,"/   3D",17,SOFT)
    var x=218.
    var sizes=[78,102,108,113,102,102,74]
    for i in NAMES.size():
        button(Rect2(x,15,sizes[i],36),NAMES[i],"tab"+str(i),current==i,false,15)
        x+=sizes[i]+8
    if available:
        button(Rect2(961,15,142,36),"Свой сдвиг","tab7",current==7,current!=7,15)
    button(Rect2(1127,14,164,38),"Открыть GLB…","open")

func projection(v):
    return VIEW.position+stage.camera.unproject_position(v)

func draw_box():
    var b=stage.box()
    if not stage.show_box or b.is_empty():
        return
    var sides=Vector3(b[0],b[2],b[1])*.05
    var corners=[]
    for i in 8:
        var p=Vector3(1 if i&1 else -1,1 if i&2 else -1,1 if i&4 else -1)*sides
        corners.append(projection(p))
    for k in 8:
        for j in [1,2,4]:
            if k&j:
                continue
            draw_line(corners[k],corners[k+j],Color(.5,.71,.86,.31),1.25,true)

func draw_axes():
    var pt=Vector2(89,633)
    for k in 3:
        var v=stage.camera.global_transform.basis.inverse()*stage.directions[k]
        var d=Vector2(v.x,-v.y)
        var ink=[ORANGE,BLUE,TEAL][k]
        draw_line(pt,pt+36.*d,ink,1.8,true)
        draw_circle(pt+36.*d,2.4,ink)
        var p=pt+50.*d
        t(p.x-9,p.y+5,["x","y","z"][k],14,ink,true,18,HORIZONTAL_ALIGNMENT_CENTER)
    draw_circle(pt,3.,WHITE)
    var width=stage.px_per_A()
    var step=1. if width>51. else 2. if width>25. else 5.
    if width>148.:
        step=.5
    if width>260.:
        step=.2
    var at=Vector2(903-width*step,676)
    draw_line(at,Vector2(903,676),SOFT,1.5)
    for x in [at.x,903]:
        draw_line(Vector2(x,672),Vector2(x,680),SOFT,1.5)
    right(903,664,str(step).trim_suffix(".0").replace(".",",")+" Å",14,SOFT,true,120)

func stage_title():
    if live_now():
        return "Свой сдвиг"
    if current==5 and show_pair() and series.shifted:
        return "После сдвигов"
    if current>=0:
        return ["Восемь атомов","Общая ячейка","Сдвиг на 90°","Сдвиг на 150°","Свободная сборка","После действия поля","Квантовый срез"][current]
    return {"vacuum":"Вакуум","response":"Отклик RPMD","pulse":"Сдвиг слоя","state":"Образец","atoms":"Атомы камеры","compression":"Общая ячейка"}[stage.meta.mode]

func marker(i,chosen):
    var p=stage.projected(i)+VIEW.position
    if not VIEW.has_point(p):
        return
    var radius=stage.meta.markers_radius_A*stage.px_per_A()+5.
    var c=WHITE if chosen else TEAL
    draw_arc(p,radius,0.,TAU,92,Color(INK,.7),5.,true)
    draw_arc(p,radius,0.,TAU,92,c,2.,true)
    var center=Vector2(clampf(p.x+radius+26,48.,897.),clampf(p.y-radius-8.,105.,679.))
    var label=str(int(stage.tags[i].proton if stage.atom else stage.tags[i].molecule))
    tile(Rect2(center-Vector2(21,14),Vector2(42,27)),INK,8,c)
    t(center.x-21,center.y+5,label,14,c,true,42,HORIZONTAL_ALIGNMENT_CENTER)

func draw_playfield():
    draw_rect(VIEW,Color("071221"))
    for j in range(28,-1,-1):
        draw_circle(Vector2(470.,390.),235.+13.*j,Color(.18,.36,.53,.013))
    draw_box()
    draw_texture_rect(stage.get_texture(),VIEW,false)
    var sub = "8 H     /     Камера "+str(int(stage.meta.cell)) if stage.atom else "96 H₂     /     "+("Центры масс" if stage.player and stage.meta.mode!="response" and stage.meta.get("representation")!="free_path_centroids" else "Центроиды")
    if live_now():
        sub="96 H₂     /     Динамика"
    if stage.meta.get("slice",0):
        sub="96 H₂     /     Срез %d из %d"%[stage.meta.slice,stage.meta.slices]
    t(34,118,stage_title(),26,WHITE,true)
    t(35,146,sub,15,SOFT)
    if current<0:
        t(35,171,file_title,14,TEAL,false,250)
    if show_pair():
        t(35,173,series.caption(),15,TEAL,true,332)
    if with_series:
        series.reference_controls(self)
    if live_now():
        t(35,173,live_caption(),15,TEAL,true,313)
    button(Rect2(797,94,110,34),"Вид   F","fit",false,false,14)
    draw_axes()
    if live_now():
        Panel96.indicators(self,live)
    if stage.selected>=0:
        marker(stage.selected,true)
    if hover_id>=0 and hover_id!=stage.selected:
        marker(hover_id,false)
    if timer>0:
        tile(Rect2(134,643,675,44),INK,9,LINE)
        t(135,671,banner,15,WHITE,true,673,HORIZONTAL_ALIGNMENT_CENTER)

func row(y:float,label:String,value:String,tint=WHITE):
    t(970,y,label,15,SOFT)
    right(1290,y,value,16,tint,true,207)

func separator(y):
    draw_line(Vector2(970,y),Vector2(1290,y),LINE)

func order_bars(a,b):
    var n=96-a-b
    var x=970.
    for j in 3:
        var w=[a,b,n][j]*320./96.
        if w>0.:
            draw_rect(Rect2(x,304,w,6),[TEAL,ORANGE,BLUE][j])
        x+=w
    for j in 3:
        var xx=[975,1079,1183][j]
        draw_circle(Vector2(xx,333),4,[TEAL,ORANGE,BLUE][j])
        t(xx+12,338,["ГПУ","ГЦК","Прочие"][j]+"  "+str(int([a,b,n][j])),14,WHITE,true)

func legend(y,x,label,ink):
    draw_circle(Vector2(x,y-5),4.5,ink)
    t(x+12,y,label,14,WHITE,true)

func graph(series):
    var lo=float(series.min())
    var hi=float(series.max())
    var pts=PackedVector2Array()
    for i in series.size():
        pts.push_back(Vector2(970.+320.*i/(series.size()-1),343.-44.*(series[i]-lo)/maxf(hi-lo,.0001)))
    draw_polyline(pts,Color("65b9dc"),1.4,true)
    draw_circle(pts[stage.sample_index()],4.,TEAL)

func draw_experiment():
    var m=stage.meta
    var mode=m.mode
    var fi=stage.sample_index()
    t(970,111,{"vacuum":"Свободный образец","response":"Сравнение копий","state":"Структура","pulse":"Отклик слоя","compression":"Сжатие","atoms":"Связывание"}[mode],24,WHITE,true)
    if mode=="state":
        var layers=m.get("sequence","------")
        row(153,"Температура",number(m.temperature_K,1)+" K",TEAL)
        if m.has("density_kg_m3"):
            row(189,"Задано" if m.stage=="NVT" else "Средняя плотность",number(m.density_kg_m3)+" кг/м³")
        else:
            row(189,"Этап",m.stage)
        if m.slice==0:
            row(225,"Слои","Не определены" if layers=="------" else layers)
        else:
            row(225,"Срез",str(int(m.slice))+" / "+str(int(m.slices)))
        if show_pair():
            var saved=series.current()
            row(261,"ГПУ + ГЦК на срез",number(saved.hcp_slice+saved.fcc_slice)+" в среднем")
        else:
            row(261,"Молекул в ячейке","96")
        var a=0
        var b=0
        for tag in stage.tags:
            a+=int(tag.get("environment")=="hcp")
            b+=int(tag.get("environment")=="fcc")
        order_bars(a,b)
    elif mode=="vacuum":
        var quantum=m.representation=="free_path_centroids"
        row(153,"В вакууме","RPMD" if quantum else "Пакеты",TEAL)
        row(189,"Группа",str(int(m.largest_group[fi]))+" / 96")
        if quantum:
            row(225,"Старт  /  срезов",number(m.temperature_K,1)+" K   /   "+str(int(m.slices)))
            row(261,"От № %d до соседа"%int(m.marker),number(m.nearest_A[fi],2)+" Å")
            graph(m.nearest_A)
        else:
            row(225,"Охлаждение","Выкл." if stage.at*m.fs_per_second>=m.release_fs else "Вкл.")
            row(261,"E / (N kB)",number(m.energy_per_molecule_K[fi],2)+" K")
            graph(m.energy_per_molecule_K)
    elif mode=="response":
        row(153,"Траектория","Контроль" if m.branch=="control" else "С импульсами",TEAL)
        row(189,"Старт  /  срезов",number(m.temperature_K,1)+" K   /   "+str(int(m.slices)))
        row(225,"Работа в опыте",number(m.pair_work_eV[fi]*1000.,3)+" мэВ")
        row(261,"Макс. разность",number(m.pair_max_A[fi],3)+" Å")
        graph(m.pair_max_A)
    elif mode=="pulse":
        var pulse=stage.pulse_at()
        row(153,"Слой  /  угол","%d   /   %d°"%[pulse.layer,pulse.angle_deg],ORANGE)
        row(189,"Температура",number(m.temperature_by_frame_K[fi],2)+" K")
        row(225,"Работа силы",number(m.work_by_frame_eV[fi],4)+" эВ")
        var v=m.order_by_frame[fi]
        row(261,"Слои","Не определены" if v[2]=="------" else v[2])
        order_bars(v[0],v[1])
    elif mode=="atoms":
        var cells=[]
        for i in stage.tags.size():
            if stage.tags[i].molecule==m.highlighted:
                cells.append(stage.position_A(i))
        row(153,"Будущая пара","H₂   № %d"%m.highlighted,ORANGE)
        if cells.size()==2:
            row(189,"Между ядрами",number(cells[0].distance_to(cells[1]),3)+" Å")
        row(225,"Связано пар","%d / 4"%m.pairs_by_frame[fi])
        row(261,"Температура",number(m.temperature_by_frame_K[fi],1)+" K")
        graph(m.temperature_by_frame_K)
    elif mode=="compression":
        var L=stage.box()
        row(153,"Камер до сборки","24",TEAL)
        row(189,"Высота",number(L[2],2)+" Å")
        row(225,"Объём",number(L[0]*L[1]*L[2],1)+" Å³")
        row(261,"Температура",number(m.temperature_by_frame_K[fi],1)+" K")
        graph(m.temperature_by_frame_K)
    separator(371)

func draw_inspector():
    draw_rect(Rect2(940,66,380,762),BOARD)
    draw_line(Vector2(940,66),Vector2(940,828),LINE)
    if live_now():
        Panel96.header(self,live)
        separator(371)
        if stage.selected<0:
            Panel96.panel(self,live)
            return
    else:
        draw_experiment()
    var i=stage.selected
    var atom=stage.atom
    var label="Ядро" if atom else "Молекула"
    if i>=0:
        label+="   № %d"%(stage.tags[i].proton if atom else stage.tags[i].molecule)
    t(970,424,label,21,WHITE,true)
    button(Rect2(1200,397,40,37),"‹","prev",false,false,22)
    button(Rect2(1249,397,40,37),"›","next",false,false,22)
    if i<0:
        t(970,478,"Выберите "+("ядро" if atom else "молекулу")+" мышью",17,WHITE,true)
        t(970,509,"Здесь появятся координаты",16,SOFT)
        t(970,533,"и номера исходных частиц.",16,SOFT)
        tile(Rect2(970,575,320,94),Color("112438"),11)
        t(986,605,"Что показывает цвет",15,TEAL,true)
        if atom:
            legend(641,991,"Будущая пара",ORANGE)
            legend(641,1145,"Другие ядра",BLUE)
        elif stage.meta.mode=="compression":
            legend(641,991,"1–8",TEAL)
            legend(641,1071,"9–16",ORANGE)
            legend(641,1164,"17–24",BLUE)
            t(1231,641,"камеры",13,SOFT)
        elif stage.meta.mode in ["response","vacuum"]:
            legend(641,991,"Цель воздействия в опыте",ORANGE)
        elif stage.meta.mode=="pulse":
            legend(641,991,"Выбранный для сдвига слой",ORANGE)
        else:
            t(986,641,"Тип окружения каждой H₂",16,WHITE)
        button(Rect2(970,707,320,47),"Выбрать первую   →","next",false,true,16)
    else:
        var v=stage.position_A(i)
        var tag=stage.tags[i]
        row(473,"Исходная камера","№ %d"%tag.cell,TEAL)
        if atom:
            row(508,"Электрон","№ %d"%tag.electron)
            row(543,"Будущая H₂","№ %d"%tag.molecule)
        else:
            row(508,"Ядра","%d   ·   %d"%tag.protons)
            row(543,"Электроны","%d   ·   %d"%tag.electrons)
        for k in 3:
            var x=970+109*k
            tile(Rect2(x,573,102,68),Color("112438"),8)
            t(x+12,596,["X","Y","Z"][k]+"   /   Å",13,[ORANGE,BLUE,TEAL][k],true)
            t(x+12,624,number(v[k],3),17,WHITE,true)
        button(Rect2(970,669,155,44),"Пара" if atom else "Из камеры","isolate",stage.isolate)
        button(Rect2(1135,669,155,44),"В центре","track",stage.tracked)
        button(Rect2(970,724,320,41),"Убрать выделение   Esc","clear")
    t(970,801,"Стрелки   /   перебор по номерам",14,SOFT)

func draw_controls():
    draw_rect(Rect2(0,710,940,118),BOARD)
    draw_line(Vector2(0,710),Vector2(940,710),LINE)
    if live_now():
        Panel96.footer(self,live)
    elif show_pair():
        series.controls(self)
    elif stage.player:
        button(Rect2(31,734,115,43),"Пауза" if stage.playing else "Повтор" if stage.at>=stage.duration else "Пуск","play",false,true,16)
        var y=TRACK.get_center().y
        var frac=stage.at/stage.duration
        var x=TRACK.position.x+TRACK.size.x*frac
        draw_line(Vector2(166,y),Vector2(724,y),LINE,5,true)
        draw_line(Vector2(166,y),Vector2(x,y),TEAL,5,true)
        draw_circle(Vector2(x,y),7,WHITE)
        t(166,798,"%d / %d фс"%[roundi(stage.at*stage.meta.fs_per_second),roundi(stage.meta.duration_fs)],15,WHITE,true)
        right(724,798,"Шаги записи   ·   %d / %d"%[stage.sample_index()+1,stage.meta.frames],14,SOFT,false,285)
        button(Rect2(753,734,68,43),"×"+str(stage.speed).trim_suffix(".0").replace(".",","),"speed",false,false,15)
        button(Rect2(831,734,78,43),"Снова","restart")
        t(753,798,"Темп показа",14,SOFT)
    else:
        button(Rect2(31,733,154,43),"Остановить" if stage.auto_rotate else "Вращение","play",false,true,16)
        button(Rect2(197,733,165,43),"Грани ячейки","box",stage.show_box,false,15)
        t(389,760,"Мышь   ·   поворот",15,WHITE)
        t(583,760,"Колесо   ·   масштаб",15,WHITE)
        right(906,760,"×"+number(stage.zoom,1),15,TEAL,true,70)
        t(32,802,"Статичный снимок   ·   вращение меняет только положение камеры",14,SOFT)

func _draw():
    draw_rect(Rect2(0,0,1320,828),INK)
    if not stage.model:
        return
    actions.clear()
    draw_playfield()
    draw_controls()
    draw_inspector()
    draw_header()

func apply(cmd:String):
    if live_now() and cmd.contains(":"):
        adjustment(cmd)
        return
    if cmd.begins_with("tab"):
        open_tab(int(cmd.substr(3)))
        return
    match cmd:
        "open":
            browse()
        "pair_next","pair_prev":
            var delta=1 if cmd=="pair_next" else -1
            series.read(self,current,posmod(series.pair+delta,13),series.branch)
        "switch_field":
            var next_branch=1-series.branch
            series.read(self,6 if current==6 else 4+next_branch,series.pair,next_branch)
        "slice_next","slice_prev":
            series.set_plane(stage,series.plane+(1 if cmd=="slice_next" else -1))
        "reference":
            show_reference()
        "replay5011":
            series.show_movie(self)
        "pair_live":
            open_live(series.original().name)
        "back_sample":
            back_to_sample()
        "basic":
            open_live("base")
        "external":
            open_live("external")
        "branch96":
            new_branch()
        "undo96":
            live.undo()
        "save96":
            checkpoint()
        "play":
            if live_now():
                live.run()
            elif stage.player:
                if stage.at>=stage.duration:
                    stage.seek(0)
                stage.playing=not stage.playing
            else:
                stage.auto_rotate=not stage.auto_rotate
        "next","prev":
            var k=1 if cmd=="next" else -1
            var id=stage.selected
            if id<0:
                id=-1 if k==1 else 0
            stage.select(posmod(id+k,stage.pieces.size()))
        "clear":
            stage.select(-1)
        "track":
            stage.tracked=not stage.tracked
        "isolate":
            stage.isolate=not stage.isolate
            stage.select(stage.selected)
        "fit":
            stage.frame_view()
        "restart":
            stage.seek(0)
            stage.playing=true
        "box":
            stage.show_box=not stage.show_box
        "speed":
            stage.speed=SPEEDS[(SPEEDS.find(stage.speed)+1)%SPEEDS.size()]
    stage.update_camera()
    queue_redraw()

func scrub(x:float):
    if stage.player:
        stage.seek((x-TRACK.position.x)/TRACK.size.x*stage.duration)

func button_down(p:Vector2):
    if TRACK.has_point(p) and stage.player:
        continue_after=stage.playing
        stage.playing=false
        scrubbing=true
        scrub(p.x)
        return
    for cmd in actions:
        if cmd[0].has_point(p):
            apply(cmd[1])
            return
    if VIEW.has_point(p):
        dragging=true
        initial=p
        hover_id=-1

func button_up(p:Vector2):
    if scrubbing:
        scrub(p.x)
        stage.playing=continue_after and stage.at<stage.duration
        scrubbing=false
    if dragging:
        if p.distance_to(initial)<=4 and VIEW.has_point(p):
            stage.select(stage.identify(p-VIEW.position))
            if live_now() and stage.selected>=0:
                live.settings("layer",live.origin.layer[stage.selected])
        dragging=false

func _input(e):
    if not stage.model or (dialog and dialog.visible) or (motion_dialog and motion_dialog.visible) or testing:
        return
    if e is InputEventKey and e.pressed and not e.echo:
        var code=e.physical_keycode if e.physical_keycode>=KEY_A and e.physical_keycode<=KEY_Z else e.keycode
        if code==KEY_C and with_series and series.reference_ready():
            show_reference()
            return
        if live_now() and live_keys(code):
            return
        if show_pair():
            match code:
                KEY_X: apply("switch_field")
                KEY_PAGEUP: apply("pair_prev")
                KEY_PAGEDOWN: apply("pair_next")
            if current==6:
                match code:
                    KEY_LEFT: apply("slice_prev")
                    KEY_RIGHT: apply("slice_next")
                    KEY_HOME: series.set_plane(stage,1)
                    KEY_END: series.set_plane(stage,256)
                if code in [KEY_LEFT,KEY_RIGHT,KEY_HOME,KEY_END]:
                    return
        if code>=KEY_1 and code<=KEY_8:
            open_tab(code-KEY_1)
        match code:
            KEY_SPACE: apply("play")
            KEY_F: apply("fit")
            KEY_O: apply("open")
            KEY_B: apply("box")
            KEY_P:
                if stage.player and stage.meta.periodic:
                    stage.wrapped=not stage.wrapped
                    stage.seek(stage.at)
                    announce("Внутри ячейки" if stage.wrapped else "Непрерывное движение через границы")
            KEY_R: if stage.player: apply("restart")
            KEY_UP: apply("prev")
            KEY_DOWN: apply("next")
            KEY_ESCAPE: apply("clear")
            KEY_ENTER: if stage.selected>=0: apply("isolate")
            KEY_LEFT,KEY_RIGHT:
                var sign_of_step=1 if e.keycode==KEY_RIGHT else -1
                if stage.player:
                    stage.playing=false
                    stage.seek((stage.sample_index()+sign_of_step)*stage.duration/(stage.meta.frames-1))
                else:
                    apply("next" if sign_of_step==1 else "prev")
    if e is InputEventMouseMotion:
        mouse=e.position
        hover_id=-1
        if dragging:
            stage.orbit(e.relative)
        elif scrubbing:
            scrub(mouse.x)
        else:
            var button_here=false
            for cmd in actions:
                button_here=button_here or cmd[0].has_point(mouse)
            if not button_here and VIEW.has_point(mouse):
                hover_id=stage.identify(mouse-VIEW.position)
            mouse_default_cursor_shape=Control.CURSOR_POINTING_HAND if button_here or hover_id>=0 else Control.CURSOR_ARROW
    if e is InputEventMouseButton:
        mouse=e.position
        if e.button_index==MOUSE_BUTTON_LEFT:
            if e.pressed:
                button_down(mouse)
            else:
                button_up(mouse)
        if e.pressed and VIEW.has_point(mouse):
            if e.button_index==MOUSE_BUTTON_WHEEL_UP:
                stage.magnify(1.13)
            if e.button_index==MOUSE_BUTTON_WHEEL_DOWN:
                stage.magnify(1./1.13)
    queue_redraw()

func capture(label):
    if capture_path.is_empty():
        await get_tree().process_frame
        return
    for i in 6:
        await RenderingServer.frame_post_draw
    var img=get_viewport().get_texture().get_image()
    var path=capture_path.path_join(label+".png")
    if img.save_png(path)!=OK:
        printerr("Could not save gallery frame")
        get_tree().quit(4)
    print(label,"  ",img.get_size())

func _demo():
    if not capture_path.is_empty():
        DirAccess.make_dir_recursive_absolute(capture_path)
    for i in [5,4,0,1,2,3,6]:
        if not open_tab(i) or (i==0 and stage.selected>=0):
            get_tree().quit(3)
            return
        stage.playing=false
        if stage.player:
            stage.seek([.95,5.6,4.27,8.][i])
        await capture(FILES[i])
        if i==5 or i==0:
            var who=stage.identify(Vector2(470,320))
            if who<0:
                who=0
            var pos=stage.projected(who)+VIEW.position
            button_down(pos)
            button_up(pos)
            if stage.selected<0:
                get_tree().quit(5)
                return
            await capture(FILES[i]+"-picked")
            apply("isolate")
            var n=0
            for obj in stage.pieces:
                n+=int(obj.visible)
            if n!=(2 if stage.atom else 4):
                get_tree().quit(6)
                return
            await capture(FILES[i]+"-solo")
            if i==5:
                var chosen=stage.selected
                stage.orbit(Vector2(24,7))
                stage.magnify(1.7)
                apply("track")
                var previous=stage.yaw
                for tab in [6,4,5]:
                    if not open_tab(tab) or stage.selected!=chosen or not stage.tracked or not stage.isolate or stage.yaw!=previous or stage.zoom!=1.7:
                        get_tree().quit(14)
                        return
                apply("fit")
                print("Same nuclei across 3 states, selection and camera preserved")
            apply("clear")
        if stage.player:
            button_down(TRACK.get_center())
            button_up(TRACK.get_center())
            if absf(stage.at-stage.duration*.5)>1.e-5:
                get_tree().quit(7)
                return
    if available:
        if not open_live("base"):
            get_tree().quit(8)
            return
        await capture("live")
        apply("play")
        if not live.step(96):
            get_tree().quit(9)
            return
        apply("play")
        await capture("live-middle")
        if not live.paused or not open_tab(3) or not open_live() or live.frame.time_fs!=960:
            get_tree().quit(10)
            return
        apply("play")
        if not live.step(144) or not live.reached() or live.frame.sequence!="ABABAB":
            get_tree().quit(11)
            return
        await capture("live-90")
        apply("undo96")
        apply("goal:1")
        live_keys(KEY_LEFT)
        if live.angle!=150:
            get_tree().quit(12)
            return
        apply("play")
        if not live.step(240) or not live.reached() or live.frame.sequence!="ABCABC":
            get_tree().quit(13)
            return
        await capture("live-150")
        print("Native game 90 and 150 degrees passed both objectives")
    print("All 7 GLB scenes, picking, isolation, timeline controls OK")
    get_tree().quit(0)
