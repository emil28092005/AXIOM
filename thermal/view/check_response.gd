extends SceneTree
# Exercise real controls in a Vulkan window or run fast without a display.
var ui
var base:=""
var failures:=0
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
    require(root.get_texture().get_image().save_png(destination.path_join(name+".png"))==OK,"Save "+name)
    print("Saved ",name)

func click(point:Vector2):
    for down in [true,false]:
        var event=InputEventMouseButton.new()
        event.button_index=MOUSE_BUTTON_LEFT
        event.position=point
        event.pressed=down
        ui._input(event)
    ui.cursor=Vector2(-1,-1)
    ui.queue_redraw()

func press(key:String):
    await cycle()
    if DisplayServer.get_name()=="headless" and ui.buttons.is_empty():
        ui.invoke(key)
    else:
        var found=false
        for item in ui.buttons:
            if item[1]==key:
                found=true
                var point=item[0].get_center()
                require(ui.hit(point)==key,"Button edge "+key)
                click(point)
                break
        require(found,"Missing button "+key)
    await cycle()

func advance_until(t:int):
    var motion=ui.pulse
    motion.goal=t
    for i in 1200:
        if not motion.active() or motion.last()>=t:
            break
        await create_timer(.025).timeout
    motion.finish(ui)
    require(motion.last()==t,"Reaching frame "+str(t)+"   "+ui.notice)

func _start():
    var args=OS.get_cmdline_user_args()
    var i=args.find("--save-shots")
    if i>=0 and i+1<args.size():
        destination=args[i+1]
    base=OS.get_environment("AXIOM_THERMAL_HOME")
    if base=="" or DirAccess.dir_exists_absolute(base):
        printerr("Choose a fresh AXIOM_THERMAL_HOME")
        quit(4)
        return
    ui=load("res://lab.tscn").instantiate()
    root.add_child(ui)
    await cycle()
    var p=ui.pulse
    if ui.section!=3 or not p.world:
        printerr("ERROR  response unavailable  ",ui.notice)
        quit(2)
        return
    ui.checking=true
    var expected=p.frames[-1]
    require(p.last()==320 and p.at==320 and p.origin.beads==128 and p.hits.size()==1,"Demo length")
    require(p.marker==21 and p.hits[0].molecule==22 and p.origin.traced and p.origin.protons[42]==42,"Labels")
    require(absf(expected.delta[21]-1.6444116393516952)<1.e-9 and expected.over==24,"Demo signal")
    require(absf(ui.cells[0].centers[21].distance_to(ui.cells[1].centers[21])-expected.delta[21])<2.e-5,"Cell seam")
    await grab("a")
    var before=expected.rms
    await press("align")
    require(p.aligned and absf(expected.drift-1./30.)<1.e-12,"COM momentum")
    require(absf(expected.delta[21]-1.6123662649341222)<1.e-10 and expected.over==28,"Aligned controls")
    require(absf(expected.rms*expected.rms+expected.drift*expected.drift-before*before)<1.e-11,"Variance decomposition")
    require(absf(ui.cells[0].centers[21].distance_to(ui.cells[1].centers[21])-expected.delta[21])<2.e-5,"Aligned display")
    require(absf(p.frames[0].v_ms[1][21].x-p.frames[0].v_ms[0][21].x-1000.*95./96.)<.001,"Aligned velocity")
    await grab("aligned")
    await press("align")
    require(expected.over==24 and expected.rms==before and not p.aligned,"Reversible alignment")
    await press("first")
    require(p.at==0 and p.frames[0].r[0]==p.frames[0].r[1] and p.frames[0].delta[21]==0.,"Paired start")
    require(absf(p.frames[0].v_ms[1][21].x-p.frames[0].v_ms[0][21].x-1000.)<.001,"Local kick")
    await press("play")
    await create_timer(.12).timeout
    await press("play")
    require(p.at>0 and not p.active(),"Replay and pause")
    await press("last")
    await press("focus")
    require(ui.track and ui.cells[0].centers[21].length()<1.e-5,"Control tracking")
    await grab("focus")
    await press("home")
    if DisplayServer.get_name()!="headless":
        click(p.panel.AREA.get_center())
        require(p.at==160,"Scrub")
        await cycle()
        var cell=ui.cells[1]
        var id=0
        while id<96:
            var at=cell.project(cell.centers[id])
            if id!=21 and cell.pick(at)==id and Rect2(Vector2.ZERO,cell.VIEW).has_point(at):
                click(at+p.panel.views[1].position)
                break
            id+=1
        require(id<96 and p.marker==id,"Picking a molecule")
        p.select_molecule(ui,21)
    await press("last")
    await press("map")
    await press("trail")
    require(not p.colors and not p.line,"Map and trajectory")
    await press("movie")
    require(FileAccess.file_exists(ui.scene_path) and FileAccess.file_exists(p.saved),"AXJ and GLB")
    require(FileAccess.file_exists(ui.scene_path.get_basename()+"-control.glb"),"GLB of control")
    var save=p.saved
    await press("reset")
    require(p.last()==0 and p.hits.size()==0,"Reset")
    await grab("start")
    await press("kick")
    await advance_until(60)
    if p.last()<60:
        quit(3)
        return
    require(absf(p.frames[60].delta[21]-.5766363460580038)<1.e-9,"Real-time replay equivalence")
    var velocities=p.frames[60].v_ms[0]
    await grab("hit")
    await press("save")
    var first=p.saved
    await press("next")
    await press("axis3")
    await press("amount1")
    await press("kick")
    await advance_until(72)
    require(p.hits.size()==2 and p.hits.back().molecule==23 and p.hits.back().delta==Vector3(0,-500,0),"Second kick")
    var repeated=p.frames[-1]
    ui.load_file(first)
    require(p.at==60 and p.hits.size()==1 and p.frames[-1].v_ms[0]==velocities,"Load previous state")
    await press("next")
    await press("kick")
    await advance_until(72)
    require(p.frames[-1].r==repeated.r and p.frames[-1].v_ms==repeated.v_ms,"Reproduced after reload")
    await grab("repeat")
    await press("step")
    require(p.origin.steps==4 and p.origin.seed==42 and p.last()==0,"Half timestep")
    await press("seed")
    require(p.origin.seed>0 and p.last()==0,"Resample momenta")
    await press("free")
    await advance_until(8)
    require(p.frames[-1].rms==0. and p.frames[-1].r[0]==p.frames[-1].r[1],"Zero-impulse control")
    ui.load_file(save)
    require(p.at==320,"Reopen first file")
    var data=FileAccess.get_file_as_bytes(first)
    data[2000]^=1
    var bad=base.path_join("broken.axj")
    var stream=FileAccess.open(bad,FileAccess.WRITE)
    stream.store_buffer(data)
    stream.close()
    ui.load_file(bad)
    require(p.at==320 and p.frames[-1].delta==expected.delta,"Refuse corrupt AXJ")
    await press("two")
    require(ui.section==0,"Back to thermal view")
    await press("response")
    require(ui.section==3 and p.last()==320,"Resume previous motion")
    await press("two")
    await press("arm13")
    await press("response")
    require(ui.section==3 and p.last()==0 and p.origin.temperature==12.7,"Thermal to dynamics")
    ui.load_file(ui.live.samples.path_join("4K.axp"))
    require(p.origin.temperature==4.2 and p.origin.beads==256,"4.2 K to dynamics")
    await press("demo")
    require(p.last()==320 and p.origin.temperature==16.5,"Return to demo")
    require(ui.overflows.is_empty(),"Text outside instrument")
    if not failures:
        print("RPMD 96 / 128, 256 beads, 2 kicks, repeat, zero response, GLBs, save, resume, CRC and thermal navigation OK")
    quit(1 if failures else 0)
