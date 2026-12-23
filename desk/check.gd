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
    require(ui.record.slot==3 and ui.record.beads==256 and ui.record.centers.size()==96,"Initial sample")
    require(ui.record.parents[21]==[6,42,48,48,42],"Origins of molecule 22")
    require(ui.record.snap.hcp==93 and ui.near[0][1]==65 and absf(ui.near[0][0]-3.477038)<1.e-5,"Crystal distances")
    require(ui.selected==21 and ui.pick(ui.project(21))==21,"No initial occlusion")
    await grab("start")
    await press("trace")
    require(ui.last_args==["--trace96",ui.demo(0),"22"],"Open origin")
    await press("move")
    require(ui.last_args==["--response",ui.demo(0)+"/4K.axp","--molecule","22"],"Selected molecule in RPMD")
    await press("warm")
    require(ui.last_args==["--thermal",ui.demo(0)+"/4K.axp"],"Thermal hand-off")
    await press("load")
    require(ui.last_args==["--isobar",ui.demo(0)+"/4K.axp","--molecule","22"],"NpT hand-off")
    await press("neighbor")
    require(ui.selected==65,"Select nearest centre")
    await press("mode2")
    require(ui.visible_ids.size()==13 and ui.visible_ids[0]==65 and ui.cell.centers[65].length()<1.e-6,"First shell")
    await grab("shell")
    await press("mode1")
    require(ui.cell.dust.visible and ui.cell.dust.multimesh.instance_count==24576,"256 x 96")
    await grab("cloud")
    await press("stage2")
    await press("move")
    require(ui.record.temperature==60. and ui.last_args==["--response",ui.demo(0)+"/hot.axp","--molecule","66"],"Hot sample")
    await select_key(KEY_D)
    require(ui.last_args==["--isobar",ui.demo(0)+"/hot.axp","--molecule","66"],"Hot sample in NpT")
    await select_key(KEY_V)
    require(ui.last_args==["--vacuum","--molecule","66"],"Same 24 chambers in vacuum")
    await press("stage0")
    require(ui.view==0 and ui.record.beads==1 and not ui.cell.dust.visible,"Classical")
    await press("sample1")
    await press("stage3")
    require(ui.record.snap.hcp==96,"Control")
    var label=ui.record.parents[65]
    await press("sample2")
    require(ui.selected==65 and ui.record.snap.fcc==96 and ui.record.parents[65]==label,"Shifted")
    await select_key(KEY_V)
    require(ui.last_args==["--vacuum",ui.base+"/thermal/free/data/5011-cool.axu","--molecule","66"],"Vacuum 5011")
    await grab("two")
    for a in 3:
        for b in 4:
            require(ui.choose(a,b),"Entry %d/%d"%[a,b])
            require(ui.record.temperature==[9.,21.,60.,4.2][b],"Temperature")
    await press("tab1")
    await grab("lab")
    for row in ui.SCIENCE:
        await press(row[2])
        require(not ui.last_args.is_empty() and ui.last_args==ui.arguments(row[2]),row[0])
    require(ui.arguments("isobar")==["--isobar"],"Pressure lab")
    await press("tab2")
    await grab("game")
    for row in ui.GAMES:
        await press(row[2])
        require(not ui.last_args.is_empty() and ui.last_args==ui.arguments(row[2]),row[0])
    await press("fresh")
    require(ui.last_args==["--layers-new"],"New sample")
    await select_key(KEY_N)
    require(ui.last_args==["--layers-new","--configure"],"Custom sample")
    await select_key(KEY_1)
    require(ui.page==0,"Keyboard tab")
    await press("sample0")
    ui.mark(21)
    await cycle()
    if DisplayServer.get_name()!="headless":
        var found=false
        for index in 96:
            var at=ui.project(index)
            if ui.hit(at)=="orbit" and ui.pick(at)==index and index!=21:
                click(at)
                require(ui.selected==index,"Picking")
                found=true
                break
        require(found,"Selectable centre")
    if DisplayServer.get_name()!="headless":
        var args_before=ui.last_args
        for state in [true,false]:
            var e=InputEventMouseButton.new()
            e.button_index=MOUSE_BUTTON_LEFT
            e.position=ui.project(ui.selected)
            e.pressed=state
            e.double_click=state
            ui._input(e)
        require(ui.last_args!=args_before and ui.last_args[0]=="--trace96","Double click on molecule")
    await select_key(KEY_RIGHT)
    require(ui.stage==2,"Keyboard stage")
    ui.open_file(ui.demo(0))
    require(ui.sample==3 and ui.record.beads==256 and ui.record.folder==ui.demo(0),"Own sample")
    ui.files(PackedStringArray([ui.demo(1)+"/hot.axp"]))
    require(ui.sample==3 and ui.stage==2 and ui.record.folder==ui.demo(1),"Own stage")
    await press("open")
    require(ui.dialog!=null and ui.dialog.visible,"Open dialog")
    ui.dialog.hide()
    await cycle()
    ui.open_file(ui.base+"/thermal/isobar/data/T14-4K-main-1")
    require(ui.last_args[0]=="--isobar" and ui.last_args[1].get_file()=="isobar.axn","AXN route")
    ui.open_file(ui.base+"/thermal/free/data/demo-fast.axu")
    require(ui.last_args[0]=="--vacuum" and ui.last_args[1].get_file()=="demo-fast.axu","AXU route")
    ui.open_file(ui.base+"/thermal/free/quantum/demo/k1200")
    require(ui.last_args[0]=="--vacuum" and ui.last_args[1].get_file()=="motion.axy","AXY route")
    ui.open_file(ui.base+"/thermal/view/data/response.axj")
    require(ui.last_args[0]=="--response","AXJ route")
    ui.open_file(ui.base+"/thermal/view/data/T165-main-1")
    require(ui.last_args[0]=="--thermal","AXT history")
    ui.open_file(ui.base+"/sample/matter/connected")
    require(ui.last_args[0]=="--auto","32 molecules")
    ui.open_file(ui.base+"/sample/layers/5011/after/two.glb")
    require(ui.last_args[0]=="--gallery","GLB route")
    ui.open_file(ui.base+"/sample/layers/5011/after/drive.axd")
    require(ui.last_args[0]=="--live96","AXD route")
    require(ui.overflows.is_empty(),"Bounds")
    if failures==0:
        print("Desktop   3 x 4 snapshots, 18 links, trace, hot/cold transfer, first shell, 24 576 points, selection, files OK")
    tree.quit(int(failures>0))
