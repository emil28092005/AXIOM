extends RefCounted

const ResponsePanel=preload("res://response_panel.gd")
const LAST_FS=2048
const RUN=160
const ACTIONS=64
const SPEEDS=[250,500,1000,1500,2000]
const AXES=[Vector3.RIGHT,Vector3.LEFT,Vector3.UP,Vector3.DOWN,Vector3.BACK,Vector3.FORWARD]
const BUILTIN="res://data/response.axj"
const THREADS=4
var world
var origin:={}
var frames:Array=[]
var hits:Array=[]
var panel=ResponsePanel.new()
var file:=""
var saved:=""
var dirty:=false
var at:=0
var goal:=0
var running:=false
var pending:=false
var replay:=false
var fraction:=0.
var marker:=21
var speed:=2
var axis:=0
var colors:=true
var aligned:=false
var line:=true
var reference:=Vector3.ZERO
var linked:=""

static func available()->bool:
    if ClassDB.class_exists("AxiomResponse"):
        return true
    if OS.get_name()!="Linux" or not FileAccess.file_exists("res://native/libaxiom_response_gd.so"):
        return false
    var code=GDExtensionManager.load_extension("res://native/response.gdextension")
    return code==GDExtensionManager.LOAD_STATUS_OK and ClassDB.class_exists("AxiomResponse")

func last()->int:
    return frames.size()-1

func active()->bool:
    return running or replay or pending

func can_kick()->bool:
    return not pending and not replay and at==last() and at<LAST_FS and hits.size()<ACTIONS

func start(ui,path:String,choose:=-1)->bool:
    if ui.live.busy():
        ui.notify("Закончите или отложите текущий расчёт нагрева.")
        return false
    if not available():
        ui.notify("Не найден модуль RPMD. Проверьте папку thermal/view/native.",5.)
        return false
    finish(ui)
    var input=ProjectSettings.globalize_path(path)
    if DirAccess.dir_exists_absolute(input):
        for name in ["response.axj","isobar.axn","last.axt","4K.axp"]:
            if FileAccess.file_exists(input.path_join(name)):
                input=input.path_join(name)
                break
    if world and input==file and ui.section!=3:
        activate(ui)
        return true
    var next=ClassDB.instantiate("AxiomResponse")
    if not next or not next.create(input,42,2,THREADS):
        ui.notify("Не удалось открыть опыт. "+(next.error() if next else "Проверьте модуль RPMD."),6.)
        return false
    if dirty and not save(ui):
        return false
    world=next
    file=input
    saved=input if input.get_extension().to_lower()=="axj" else ""
    dirty=false
    origin=world.info()
    marker=choose if choose>=0 and choose<96 else 21
    hits.clear()
    frames.clear()
    for i in origin.events:
        hits.append(world.event(i))
    if hits.size()>0:
        marker=hits.back().molecule-1
    for i in origin.elapsed+1:
        append(world.read(i))
    at=last()
    goal=at
    activate(ui)
    return true

func activate(ui):
    ui.auto_play=false
    ui.motion=false
    linked=ui.b().folder
    ui.section=3
    ui.track=false
    ui.yaw=-.48
    ui.pitch=.24
    ui.zoom=1.02
    ui.notice=""
    ui.remaining=0.
    # Translate both periodic images by the same, fixed vector. Keep
    # the initial tracer away from the seam between copies of the cell.
    reference=frames[0].r[0][marker]-origin.box*Vector3(-.23,-.27,.20)
    panel.invalidate()
    ui.update()

func append(f):
    f.lab_r=f.r[1]
    f.lab_v=f.v_ms[1]
    f.lab_delta=f.delta
    project_frame(f)
    frames.append(f)

func project_frame(f):
    f.r[1]=f.aligned if aligned else f.lab_r
    f.v_ms[1]=f.aligned_v if aligned else f.lab_v
    f.delta=f.relative if aligned else f.lab_delta
    var total=0.
    var n=0
    var peak=0.
    for i in 96:
        var d=f.delta[i]
        total+=d*d
        peak=maxf(peak,d)
        if d>=.05:n+=1
    f.rms=sqrt(total/96.)
    f.over=n
    f.peak=peak

func update(ui):
    if not world or not frames:
        return
    var f=frames[at]
    for k in 2:
        var cell=ui.cells[k]
        var center=f.r[0][marker] if ui.track else reference
        cell.response(f,k,origin.box,marker,colors,center)
        cell.orient(ui.yaw,ui.pitch,ui.zoom,false)
    ui.queue_redraw()

func select_molecule(ui,id:int):
    if id<0 or id>=96:
        return
    marker=id
    panel.invalidate()
    update(ui)

func error(ui):
    running=false
    replay=false
    goal=last()
    ui.notify("Расчёт остановлен. "+world.error(),6.)

func poll(ui,wait:bool):
    if not pending:
        return
    var state=world.poll(wait)
    if state==1:
        return
    pending=false
    if state<0:
        error(ui)
        return
    append(world.read(-1))
    at=last()
    dirty=true
    if at>=goal:
        running=false
    panel.invalidate()
    update(ui)

func finish(ui):
    running=false
    replay=false
    if pending:
        poll(ui,true)

func tick(ui,dt:float):
    if pending:
        poll(ui,false)
    if running and not pending and last()<goal:
        pending=world.begin_step(1)
        if not pending:
            error(ui)
    if replay:
        fraction+=dt*34.
        if fraction>=1.:
            at=mini(last(),at+mini(6,int(fraction)))
            fraction-=floorf(fraction)
            replay=at<last()
            update(ui)

func kick(ui):
    if pending:
        poll(ui,true)
    if not can_kick():
        ui.notify("Перейдите в конец записи. Доступно до 64 импульсов за 2 048 фс.")
        return
    var vector=AXES[axis]*SPEEDS[speed]
    if not world.kick(marker+1,vector):
        error(ui)
        return
    hits.append(world.event(hits.size()))
    frames.pop_back()
    append(world.read(-1))
    goal=mini(LAST_FS,last()+RUN)
    dirty=true
    replay=false
    running=true
    panel.invalidate()
    update(ui)

func seek(ui,fs:int):
    finish(ui)
    at=clampi(fs,0,last())
    update(ui)

func play(ui):
    if active():
        finish(ui)
    elif at==last() and goal>last():
        running=true
    elif last()>0:
        if at==last():
            at=0
        replay=true
        fraction=0.
    else:
        free_run(ui)
    update(ui)

func free_run(ui):
    finish(ui)
    if last()>=LAST_FS:
        ui.notify("Достигнут предел одной записи. Сохраните её и начните заново.")
        return
    at=last()
    goal=mini(LAST_FS,last()+RUN)
    running=true
    update(ui)

func reset(ui,seed:int,steps:int):
    finish(ui)
    if dirty and not save(ui):
        return
    if not world.reset(seed,steps):
        error(ui)
        return
    origin=world.info()
    saved=""
    frames.clear()
    hits.clear()
    append(world.read(0))
    at=0
    goal=0
    dirty=false
    panel.invalidate()
    update(ui)

func save(ui)->bool:
    finish(ui)
    var folder=ui.live.destination
    if DirAccess.make_dir_recursive_absolute(folder)!=OK:
        ui.notify("Не удалось создать каталог "+folder,6.)
        return false
    var name="Response-"+Time.get_datetime_string_from_system().replace(":","-")+"-"+str(OS.get_process_id())+"-"+str(Time.get_ticks_msec())+".axj"
    var target=folder.path_join(name)
    if not world.save_track(target):
        ui.notify("Сохранение не удалось. "+world.error(),6.)
        return false
    saved=target
    ui.live.last_folder=folder
    dirty=false
    ui.notify("Обе копии сохранены    ·    "+name+"    ·    «В папку»",6.)
    return true

func export_pair(ui):
    if not origin.traced:
        ui.notify("Для GLB нужны метки исходных частиц. Запись AXJ можно сохранить клавишей S.",5.)
        return
    if last()==0:
        ui.notify("Для анимации сделайте хотя бы один шаг.")
        return
    if not save(ui):
        return
    var exporter=OS.get_environment("AXIOM_THERMAL_EXPORTER")
    var gallery=OS.get_environment("AXIOM_THERMAL_GALLERY")
    if exporter.is_empty():
        exporter=ProjectSettings.globalize_path("res://../../layers/glb96.py")
    var main=saved.get_basename()+".glb"
    for arm in 2:
        var target=main if arm==0 else saved.get_basename()+"-control.glb"
        var argv=["-B",exporter,saved,target]
        if arm==1:
            argv.append("--control")
        var lines=[]
        if OS.execute("python3",argv,lines,true)!=0 or not FileAccess.file_exists(target):
            ui.notify("Файл AXJ записан. Не удалось сохранить обе сцены. "+" ".join(lines).strip_edges().left(74),6.)
            return
    ui.scene_path=main
    if not ui.checking and FileAccess.file_exists(gallery):
        OS.create_process(gallery,["--gallery",main])
    ui.notify("Сохранены два GLB и запись AXJ с полными путями. Файлы доступны через «В папку».",6.)

func control(ui,key:String):
    if key.begins_with("axis"):
        axis=int(key[-1])
    elif key.begins_with("amount"):
        speed=int(key[-1])
    else:
        match key:
            "kick":kick(ui)
            "free":free_run(ui)
            "play":play(ui)
            "last":seek(ui,last())
            "first":seek(ui,0)
            "reset":reset(ui,origin.seed,origin.steps)
            "seed":reset(ui,randi_range(1,90000000),origin.steps)
            "step":reset(ui,origin.seed,4 if origin.steps==2 else 2)
            "prev":select_molecule(ui,posmod(marker-1,96))
            "next":select_molecule(ui,(marker+1)%96)
            "align":
                aligned=not aligned
                for frame in frames:
                    project_frame(frame)
                panel.invalidate()
                update(ui)
            "map":
                colors=not colors
                update(ui)
            "trail":line=not line
            "save":save(ui)
            "movie":export_pair(ui)
            "focus":
                ui.track=not ui.track
                ui.zoom=2.2 if ui.track else 1.02
                update(ui)
            "home":
                ui.zoom=1.02
                ui.track=false
                ui.motion=false
                ui.pitch=.24
                ui.yaw=-.48
                update(ui)
            "demo":
                if file==ProjectSettings.globalize_path(BUILTIN):
                    file=""
                start(ui,BUILTIN)
    ui.queue_redraw()

func key(ui,k:int,shift:bool,echo:bool):
    if echo and not k in [KEY_LEFT,KEY_RIGHT,KEY_UP,KEY_DOWN]:
        return
    match k:
        KEY_SPACE:play(ui)
        KEY_ENTER,KEY_KP_ENTER:kick(ui)
        KEY_HOME:seek(ui,0)
        KEY_END:seek(ui,last())
        KEY_LEFT,KEY_RIGHT:seek(ui,at+(10 if shift else 1)*(1 if k==KEY_RIGHT else -1))
        KEY_UP,KEY_DOWN:control(ui,"next" if k==KEY_UP else "prev")
        KEY_S:save(ui)
        KEY_O:ui.open_dialog()
        KEY_G:export_pair(ui)
        KEY_F:control(ui,"focus")
        KEY_H:control(ui,"home")
        KEY_B:ui.show_box=not ui.show_box
        KEY_T:control(ui,"trail")
        KEY_C:control(ui,"align")
        KEY_M:control(ui,"map")
        KEY_Z:control(ui,"reset")
        KEY_ESCAPE:ui.invoke("two")
        KEY_X,KEY_Y:axis=(0 if k==KEY_X else 2)+(1 if shift else 0)
        KEY_1,KEY_2,KEY_3,KEY_4,KEY_5:speed=k-KEY_1
    ui.queue_redraw()
