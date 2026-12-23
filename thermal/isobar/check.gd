extends RefCounted

var tree
var ui
var dest:=""
var failures:=0
func require(ok,which:String):
    if not ok:
        printerr("ERROR  ",which)
        failures+=1

func cycle():
    for _i in 3:await tree.process_frame

func grab(name:String):
    if not dest:return
    for _i in 6:await RenderingServer.frame_post_draw
    require(tree.root.get_texture().get_image().save_png(dest.path_join(name+".png"))==OK,"Screenshot "+name)
    print("Saved ",name)

func click(p:Vector2):
    for status in [true,false]:
        var e=InputEventMouseButton.new()
        e.button_index=MOUSE_BUTTON_LEFT
        e.position=p
        e.pressed=status
        ui._input(e)
    ui.cursor=Vector2(-1,-1)
    ui.queue_redraw()

func press(id:String):
    await cycle()
    var found=false
    for item in ui.buttons:
        if item[1]==id:
            found=true
            var point=item[0].get_center()
            require(ui.hit(point)==id,"Hit box "+id)
            click(point)
            break
    if not found and DisplayServer.get_name()=="headless" and ui.buttons.is_empty():
        found=true
        ui.invoke(id)
    require(found,"Missing "+id)
    await cycle()

func select_key(k:int):
    var e=InputEventKey.new()
    e.keycode=k
    e.pressed=true
    ui._input(e)
    await cycle()

func run(parent,panel,args):
    tree=parent
    ui=panel
    var i=args.find("--save-shots")
    if i>=0:
        dest=args[i+1]
    await cycle()
    require(ui.shown.size()==2 and ui.shown[0].done==3600 and ui.shown[1].done==3600,"Load pressure records")
    require(ui.shown[0].beads==128 and absf(ui.shown[0].means.d-86.531)<.01,"Native density")
    require(ui.shown[0].means.i>.40 and ui.shown[1].means.i<.05,"Order contrast")
    require(absf(ui.shown[1].trace[0].d-105.43257)<1.e-4,"Hot starting volume")
    await grab("cold")
    await press("first")
    require(ui.index==0 and ui.cells[0].L!=ui.cells[1].L,"Native cell lengths")
    await grab("initial")
    await press("play")
    for n in 10:await tree.process_frame
    await press("last")
    require(not ui.running and ui.index==360,"Final pressure step")
    await select_key(KEY_LEFT)
    require(ui.index==359,"Scrub one frame")
    await press("cloud")
    require(ui.cloud and ui.cells[0].dust.visible and ui.cells[0].dust.multimesh.instance_count==12288,"Path cloud")
    await grab("cloud")
    await press("plain")
    await press("pair2")
    await press("plot1")
    require(ui.group==2 and ui.curve==1 and ui.shown[0].means.i<.05,"16 K pair")
    await grab("dense")
    await select_key(KEY_UP)
    require(ui.chosen==0,"Select first molecule")
    await press("focus")
    require(ui.track and ui.zoom>2.,"Follow")
    await press("home")
    if DisplayServer.get_name()!="headless":
        var found=false
        for id in 96:
            var p=ui.cells[1].project(ui.cells[1].centers[id])
            var pos=ui.SITES[1].position+p
            if ui.hit(pos)=="orbit1" and ui.cells[1].pick(p)==id:
                click(pos)
                require(ui.chosen==id,"Molecule selection")
                found=true
                break
        require(found,"Picking target")
        await cycle()
        click(ui.CHART.get_center())
        require(ui.index==180,"History click")
    await press("last")
    await press("pulse1")
    require(ui.last_link==["--response",ui.shown[1].file,"--molecule",str(ui.chosen+1)],"Pass input to RPMD")
    await press("echo")
    require(ui.last_medium.ends_with(".axv") and FileAccess.file_exists(ui.last_medium),"Transfer to Echo")
    require(ui.recent==ui.last_medium.get_base_dir(),"Folder points at AXV")
    await press("scene0")
    require(ui.recent==ui.last_scene.get_base_dir(),"Folder points at GLB")
    require(ui.last_scene.ends_with(".glb") and FileAccess.file_exists(ui.last_scene),"GLB export")
    ui.remaining=0.
    ui.chosen=-1
    ui.notice=""
    for j in 6:
        await press("pair"+str(j))
        require(ui.group==j and ui.both_ready() and ui.shown[0].pressure==ui.shown[1].pressure,"Both starts "+str(j))
    await press("compression")
    require(ui.compare==1 and ui.shown[1].pressure==1. and not ui.shown[1].hot,"Two pressures")
    await press("plot0")
    await grab("compression")
    await press("swap")
    require(ui.compare==2 and ui.shown[0].hot and ui.shown[1].hot,"Two pressures for hot start")
    await grab("load")
    await press("compression")
    require(ui.study.ok,"Summary tables")
    if not ui.study.ok:
        tree.quit(1)
        return
    await press("grid")
    require(ui.grid==1 and ui.shown[0].beads==64,"64 slices")
    await press("next")
    require(ui.seed_index==2,"Next repeat")
    await press("prev")
    await press("grid")
    await press("page1")
    require(ui.study.number==66 and ui.study.all.size()==66,"Ensemble file")
    await grab("density")
    await press("value1")
    await press("point3")
    await grab("order")
    await press("value2")
    await grab("mechanical")
    await press("resolution")
    await press("value0")
    require(ui.study.grid==1 and ui.study.index==2,"Discretization change")
    await grab("grid")
    await press("method")
    await grab("method")
    await press("method")
    await press("rep3")
    require(ui.grid==1 and ui.seed_index==3 and ui.group==2,"Series to trajectory")
    await press("page1")
    await press("press1")
    require(ui.compare==2 and ui.shown[1].hot and ui.shown[1].pressure==1.,"Compression link")
    await press("open")
    require(ui.picker!=null and ui.picker.visible,"File picker")
    ui.picker.hide()
    await cycle()
    await press("new")
    require(ui.section==2,"New pressure run")
    await grab("setup")
    await press("pre5")
    require(ui.trial.pascal==1000000 and ui.trial.t==160,"1 MPa")
    await press("atm")
    require(ui.trial.pascal==101325 and ui.trial.t==160,"1 atm")
    await press("run2")
    require(ui.trial.resolution==3,"Study preset")
    ui.trial.slide(ui,"setT",94)
    ui.trial.slide(ui,"setP",639)
    require(ui.trial.pascal==5000000 and ui.trial.t==40,"Range limits")
    await press("pre2")
    await press("run0")
    await press("grid0")
    await press("side1")
    await press("hot")
    require(ui.trial.source==1 and ui.trial.pascal==21548,"Hot experiment")
    ui.open_file(ui.sample.samples.path_join("4K.axp"))
    require(ui.trial.source==2 and ui.section==2,"Own AXP")
    await press("launch")
    require(ui.trial.busy() and ui.section==0,"Start CLI")
    var start=Time.get_ticks_msec()
    while ui.trial.busy() and ui.trial.current<10 and Time.get_ticks_msec()-start<18000:
        await tree.process_frame
    require(ui.trial.current>=10,"Published first frames")
    if ui.trial.busy():
        await press("halt")
    await suspense()
    if not ui.other or ui.other.final:
        require(false,"Expected a paused experiment")
    else:
        var pause=ui.other.file
        var position=ui.other.done
        await grab("pause")
        ui.open_file(pause)
        require(not ui.other.final and position>0 and ui.other.done==position,"Load pause")
        await press("resume")
        await suspense()
        require(ui.other.final and ui.other.done==200 and ui.other.means.samples==15,"Resume selection")
        require(ui.other.file!=pause and FileAccess.file_exists(pause),"New destination without overwriting original")
        require(FileAccess.file_exists(ui.other.file.get_base_dir().path_join("isobar.csv")),"CSV created")
        await press("mine")
        require(ui.shown[1]==ui.other,"Return to own sample")
        await press("pulse1")
        require(ui.last_link[1]==ui.other.file,"New sample in RPMD")
        ui.remaining=0.
        ui.notice=""
        ui.update()
        await grab("finished")
        var data=ui.other.bytes.duplicate()
        var path=ui.other.file.get_base_dir().path_join("bad.axn")
        data[4]^=1
        var out=FileAccess.open(path,FileAccess.WRITE)
        out.store_buffer(data)
        out.close()
        var old=ui.other
        ui.open_file(path)
        require(ui.other==old,"Reject corrupt input")
    require(ui.overflows.is_empty(),"Bounds")
    if failures==0:print("NpT 96   volume, paths, GLB, recorder, pause, recovery, RPMD and chart OK")
    tree.quit(int(failures>0))

func suspense():
    var start=Time.get_ticks_msec()
    while ui.trial.busy() and Time.get_ticks_msec()-start<40000:
        await tree.process_frame
    require(not ui.trial.busy(),"Test timeout")
    await cycle()
