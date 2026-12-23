extends SceneTree
# Automated interaction and file-integrity checks. Only writes to a caller-
# supplied scratch folder. Can run headless or with a real Vulkan display.
const Record=preload("res://record.gd")
var ui
var base:=""
var failures:=0
var live_count:=0
var destination:=""

func _initialize():
    call_deferred("_start")

func require(ok,why:String):
    if not ok:
        printerr("ERROR  ",why)
        failures+=1

func cycle(n:=3):
    for i in n:
        await process_frame

func grab(name:String):
    if destination=="":
        return
    for i in 6:
        await RenderingServer.frame_post_draw
    var image=root.get_texture().get_image()
    require(image.save_png(destination.path_join(name+".png"))==OK,"Save "+name)
    print("Saved ",name)

func press(key:String):
    await cycle()
    var found=false
    for item in ui.buttons:
        if item[1]==key:
            found=true
            var point=item[0].get_center()
            require(ui.hit(point)==key,"Button edge "+key)
            for down in [true,false]:
                var event=InputEventMouseButton.new()
                event.button_index=MOUSE_BUTTON_LEFT
                event.position=point
                event.pressed=down
                ui._input(event)
            ui.cursor=Vector2(-1,-1)
            ui.queue_redraw()
            break
    if not found:
        if DisplayServer.get_name()=="headless" and ui.buttons.is_empty():
            ui.invoke(key)
        else:
            require(false,"Missing button "+key)
    await cycle()

func pause_job(step:int)->bool:
    for _i in range(600):
        await create_timer(.05).timeout
        if not ui.live.busy():
            break
        if ui.live.monitor.last_sweep>=step:
            return true
    return false

func done()->bool:
    for _i in range(650):
        if not ui.live.busy():
            return true
        await create_timer(.08).timeout
    return false

func _start():
    base=OS.get_environment("AXIOM_THERMAL_HOME")
    var cmd=OS.get_cmdline_user_args()
    var shot=cmd.find("--save-shots")
    if shot>=0 and shot+1<cmd.size():
        destination=cmd[shot+1]
    if base=="" or DirAccess.dir_exists_absolute(base):
        printerr("Choose a fresh AXIOM_THERMAL_HOME")
        quit(4)
        return
    ui=load("res://lab.tscn").instantiate()
    root.add_child(ui)
    await cycle()
    if ui.fatal!="":
        printerr(ui.fatal)
        quit(2)
        return
    ui.checking=true
    for j in 7:
        var rec=ui.read(j)
        if not rec:
            printerr("Missing sample ",j)
            quit(2)
            return
        require(rec.trace.size()==341 and rec.steps==3400 and rec.warm==1000 and rec.radial.size()==128,"Reference length")
        require(rec.beads==(256 if j==0 else 128),"Beads")
        for i in 96:
            var avg=Vector3.ZERO
            for b in rec.beads:
                avg+=rec.position(340,i,b+1)/rec.beads
            require(avg.distance_to(rec.position(340,i))<.00005,"Centroid does not match beads")
    require(ui.pair==[3,4],"Initial temperatures")
    await press("arm00")
    await press("arm14")
    require(ui.a().temperature==5. and ui.b().temperature==16.5,"Condition change")
    await press("bead")
    await press("prev")
    require(ui.slice_id==256 and ui.cells[0].last_frame[3]==256 and ui.cells[1].last_frame[3]==128,"Slice mapping")
    await press("export")
    require("slice-128" in ui.scene_path and FileAccess.file_exists(ui.scene_path),"GLB of actual right-hand slice")
    await press("cloud")
    require(ui.mode==2 and ui.cells[0].dust.multimesh.instance_count==96*256,"Cloud geometry")
    await press("first")
    require(ui.t==0 and ui.mode==0,"Start rewind")
    await press("play")
    await create_timer(.25).timeout
    await press("play")
    require(ui.t>0 and not ui.auto_play,"Replay")
    await press("last")
    await press("chart3")
    require(ui.graph.metric==3,"Radial distribution")
    await press("table")
    require(ui.section==1 and ui.marks.main.size()==7,"Ensemble table")
    await press("msd")
    await press("sample2")
    require(not ui.marks.energy and ui.marks.selection==2,"MSD table")
    if ui.marks.complete:
        await press("grids")
        require(ui.marks.grid and ui.marks.half.size()==6 and ui.marks.number==66,"Two grids")
        await press("grids")
    await press("method")
    require(ui.marks.method,"Reference notes")
    await press("method")
    await press("ctrl1")
    require(ui.pair==[5,4] and ui.section==0,"Density control")
    await press("new")
    require(ui.section==2,"Parameter screen")
    await press("set4")
    await press("grid0")
    await press("moreT")
    await press("lessT")
    await press("moreN")
    await press("lessN")
    require(ui.live.temp==165 and ui.live.rho==223 and ui.live.p==0,"Controls")
    await grab("form")
    await press("start")
    if not await pause_job(20):
        printerr("Worker startup failed  ",ui.notice)
        quit(5)
        return
    require(ui.b()==ui.live.monitor and not ui.b().final and ui.b().temperature==16.5,"Live transfer")
    live_count=ui.b().trace.size()
    await grab("live")
    await press("new")
    await press("quit-job")
    if not await done() or ui.live.pause_file=="":
        printerr("Checkpoint not created  ",ui.notice)
        quit(6)
        return
    await grab("pause")
    var file=ui.live.pause_file
    require(FileAccess.file_exists(file),"Paused file")
    await press("skip")
    ui.load_file(file)
    require(ui.live.pause_file==file,"Load from disk")
    await press("start")
    if not await done() or not ui.b().final:
        printerr("Resume failed  ",ui.notice)
        quit(7)
        return
    var result=ui.b()
    var folder=ui.live.last_folder
    require(folder!=file.get_base_dir() and result.trace.size()==21 and result.steps==200 and result.final,"Completed continuation")
    await press("arm11")
    ui.load_file(folder.path_join("run.csv"))
    require(ui.b().final and ui.b().means==result.means,"External run readback")
    require(ui.normalized() and ui.a().steps==3400 and ui.b().steps==200,"Two durations")
    await press("chart0")
    ui.seek(1700)
    require(ui.cells[0].last_frame[1]==170 and ui.cells[1].last_frame[1]==10,"50 percent")
    await grab("durations")
    await press("axis")
    require(not ui.normalized() and ui.cells[1].last_frame[1]==20,"Absolute sweep")
    await press("axis")
    await press("arm07")
    await press("cloud")
    require(ui.b().final and ui.mode==2 and not ui.auto_play,"Cloud after custom result")
    await grab("custom")
    await press("export")
    require("centres" in ui.scene_path and FileAccess.file_exists(ui.scene_path),"GLB after resume")
    var fake=base.path_join("invalid")
    require(DirAccess.make_dir_absolute(fake)==OK,"Scratch")
    var raw=FileAccess.get_file_as_bytes(folder.path_join("frames.axtv"))
    raw[97]^=4
    var broken=FileAccess.open(fake.path_join("frames.axtv"),FileAccess.WRITE)
    broken.store_buffer(raw)
    broken.close()
    var damaged=Record.new()
    require(not damaged.open(fake),"CRC check on replay")
    ui.load_file(fake.path_join("run.csv"))
    require(ui.b().means==result.means,"Broken import left state intact")
    ui.load_file(ui.live.samples.path_join("hot.axp"))
    require(ui.section==2 and ui.live.source==2 and ui.live.input_type(ui.live.filename)==1,"Hot start")
    ui.load_file(ui.live.samples.path_join("4K.axp"))
    require(ui.live.input_type(ui.live.filename)==0,"Cold start")
    require(ui.overflows.is_empty(),"Text outside instrument")
    if not failures:
        print("7 records, 2387 frames, full paths, charts, controls, live acquisition, pause, resume, CRC, import and GLB OK")
    quit(1 if failures else 0)
