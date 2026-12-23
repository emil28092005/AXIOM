extends SceneTree

# The same display/controller code as the player. --all traverses every
# imaginary-time slice. --moves actually integrates each suggested trajectory.
var ui
var args:PackedStringArray
var poses:=0
var starts:=0
var solutions:=0
var images:=""
var branches:=""

func _initialize():
    call_deferred("_run")

func option(flag):
    var i=args.find(flag)
    return args[i+1] if i>=0 and i+1<args.size() else ""

func _run():
    args=OS.get_cmdline_user_args()
    images=option("--images")
    branches=option("--branches")
    if images:
        DirAccess.make_dir_recursive_absolute(images)
    if branches:
        DirAccess.make_dir_recursive_absolute(branches)
    ui=load("res://gallery.tscn").instantiate()
    root.add_child(ui)
    ui.testing=true
    ui.capture_path=images
    await process_frame
    if not ui.with_series or not ui.show_pair():
        printerr("Missing series")
        quit(1)
        return
    if "--moves" in args and not ui.available:
        printerr("Motion library required")
        quit(2)
        return
    for i in 13:
        for branch in [0,1]:
            if not await inspect(i,branch):
                printerr("Error at pair ",i," branch ",branch)
                quit(3)
                return
    if starts!=14 or ("--moves" in args and solutions!=28):
        quit(4)
        return
    ui.apply("pair_next")
    if ui.series.pair!=0:
        quit(5)
        return
    ui.apply("pair_prev")
    if ui.series.pair!=12:
        quit(6)
        return
    if not await compare_reference():
        quit(8)
        return
    if ui.available and (not ui.open_live("base") or ui.live.frame.sequence!="ACABAB"):
        quit(7)
        return
    print("26 outcomes, ",poses," slices on screen, ",starts," prepared samples, ",solutions," full solutions")
    quit(0)

func inspect(i:int,b:int) -> bool:
    var s=ui.series
    var view=ui.stage
    if not s.read(ui,4+b,i,b):
        return problem("if not s.read(ui,4+b,i,b):")
    var row=s.current()
    if view.meta.sequence!=row.layers4 or absf(view.meta.density_kg_m3-row.density)>1.e-8:
        return problem("if view.meta.sequence!=row.layers4 or absf(view.meta.density_kg_m3-row.density)>1.e-8:")
    var counts=Vector2i.ZERO
    for tag in view.tags:
        counts.x+=int(tag.environment=="hcp")
        counts.y+=int(tag.environment=="fcc")
    if counts!=Vector2i(row.hcp,row.fcc):
        return problem("if counts!=Vector2i(row.hcp,row.fcc):")
    if i==7 or i==5 or i==11:
        await ui.capture(row.name)
    view.select(14)
    var id=view.tags[14].duplicate(true)
    var spin=view.yaw
    if not ui.open_tab(6) or view.selected!=14 or s.branch!=b:
        return problem("if not ui.open_tab(6) or view.selected!=14 or s.branch!=b:")
    var total=Vector2i.ZERO
    var every="--all" in args
    for k in (range(1,257) if every else [1,37,128,256]):
        total+=s.set_plane(view,k)
        poses+=1
        var check=(13*k)%96
        var px=view.position_A(check)
        for axis in 3:
            var value=s.paths.decode_double(120+((k-1)*96+check)*24+8*axis)
            var lb=view.meta.box_A[axis]
            if absf(px[axis]-wrapf(value,-lb*.5,lb*.5))>.00001:
                return problem("if absf(px[axis]-wrapf(value,-lb*.5,lb*.5))>.00001:")
        if images and k==37 and i==5 and b==1:
            await ui.capture("slice37")
    if every and total!=Vector2i(roundi(row.hcp_slice*256),roundi(row.fcc_slice*256)):
        return problem("if every and total!=Vector2i(roundi(row.hcp_slice*256),roundi(row.fcc_slice*256)):")
    ui.apply("switch_field")
    if s.branch==b or s.plane!=256 or view.selected!=14 or view.tags[14].seed!=id.seed or view.yaw!=spin:
        return problem("if s.branch==b or s.plane!=256 or view.selected!=14 or view.tags[14].seed!=id.seed or view.yaw!=spin:")
    ui.apply("slice_prev")
    if s.plane!=255 or view.meta.slice!=255:
        return problem("if s.plane!=255 or view.meta.slice!=255:")
    s.set_plane(view,1)
    if not ui.open_tab(4+b) or view.selected!=14 or view.tags[14].protons!=id.protons or view.tags[14].electrons!=id.electrons:
        return problem("if not ui.open_tab(4+b) or view.selected!=14 or view.tags[14].protons!=id.protons or view.tags[14].electrons!=id.electrons:")
    view.select(-1)
    if row.layers9!="------":
        starts+=1
        if not s.choices.has(row.name):
            return problem("if not s.choices.has(row.name):")
        if ui.available:
            if not await drive(row,id):
                return problem("if not await drive(row,id):")
    return true

func drive(row,id) -> bool:
    ui.apply("pair_live")
    if not ui.live_now() or ui.active_key!=row.name or ui.live.frame.sequence!=row.layers9:
        return problem("if not ui.live_now() or ui.active_key!=row.name or ui.live.frame.sequence!=row.layers9:")
    if ui.stage.tags[14].protons!=id.protons or ui.stage.tags[14].electrons!=id.electrons:
        return problem("lost the original protons or electrons")
    ui.hint()
    if "слой " not in ui.banner or "0,40" not in ui.banner:
        return problem("no hint for "+row.name)
    if "--moves" in args:
        for goal in [0,1]:
            ui.live.goal=goal
            var moves=ui.series.choices[row.name]["hcp" if goal==0 else "fcc"]
            if moves.size()<1 or moves.size()>2:
                return problem("if moves.size()<1 or moves.size()>2:")
            for move in moves:
                ui.live.settings("layer",int(move[0]))
                ui.live.settings("angle",int(move[1]))
                ui.live.settings("strength",3)
                if not ui.live.run() or not ui.live.step(76):
                    return problem("if not ui.live.run() or not ui.live.step(76):")
                var progress=ui.live.frame.time_fs
                ui.apply("back_sample")
                if not ui.show_pair() or ui.series.current().name!=row.name or not ui.live.paused:
                    return problem("if not ui.show_pair() or ui.series.current().name!=row.name or not ui.live.paused:")
                ui.apply("pair_live")
                if not ui.live_now() or ui.live.frame.time_fs!=progress or not ui.live.run() or not ui.live.step(164):
                    return problem("if not ui.live_now() or ui.live.frame.time_fs!=progress or not ui.live.run() or not ui.live.step(164):")
            if not ui.live.reached() or absf(ui.live.frame.drift_eV)>.0001 or ui.live.frame.time_fs!=2400*moves.size():
                return problem("if not ui.live.reached() or absf(ui.live.frame.drift_eV)>.0001 or ui.live.frame.time_fs!=2400*moves.size():")
            print(row.name,"  ",goal,"   ",ui.live.frame.sequence,"   ",moves)
            if branches and not ui.live.branch(branches.path_join(row.name+"-"+str(goal))):
                printerr(ui.live.error)
                return problem("printerr(ui.live.error)")
            solutions+=1
            if row.name=="5011-24" and goal==1:
                await ui.capture("two-moves")
            for move in moves:
                if not ui.live.undo():
                    return problem("if not ui.live.undo():")
            if ui.live.frame.time_fs!=0:
                return problem("if ui.live.frame.time_fs!=0:")
    ui.apply("back_sample")
    return ui.show_pair() and ui.series.current().name==row.name

# Verify the pre-recorded pair without replacing the state of a running game.
func compare_reference() -> bool:
    var s=ui.series
    var view=ui.stage
    if not s.reference_ready() or not s.read(ui,5,11,1):
        return problem("missing pair 5011")
    if s.shifted or view.meta.sequence!="ACACAC":
        return problem("wrong control")
    await ui.capture("5011-control")
    view.select(14)
    var id=view.tags[14].duplicate(true)
    var yaw=view.yaw
    ui.apply("reference")
    if not s.shifted or view.meta.sequence!="ACBACB" or view.selected!=14 or view.yaw!=yaw:
        return problem("state swap")
    if view.tags[14].protons!=id.protons or view.tags[14].electrons!=id.electrons or view.tags[14].seed!=id.seed:
        return problem("wrong tracer after two shifts")
    for tag in view.tags:
        if tag.environment!="fcc":
            return problem("cold result classification")
    view.select(-1)
    await ui.capture("5011-after")
    view.select(14)
    if not ui.open_tab(6) or not s.shifted:
        return problem("missing slices")
    var total=Vector2i.ZERO
    for plane in range(1,257):
        total+=s.set_plane(view,plane)
        var r=view.position_A(93)
        for k in 3:
            var x=s.paths.decode_double(120+((plane-1)*96+93)*24+8*k)
            var lb=view.meta.box_A[k]
            if absf(r[k]-wrapf(x,-lb*.5,lb*.5))>.00001:
                return problem("recorded position")
    if total!=Vector2i(1,353):
        return problem("recorded slices")
    s.set_plane(view,37)
    ui.apply("reference")
    if s.shifted or s.plane!=37 or view.selected!=14 or view.meta.sequence!="ACACAC":
        return problem("control slice")
    ui.apply("reference")
    if not s.shifted or s.plane!=37 or view.selected!=14 or view.meta.sequence!="ACBACB":
        return problem("shifted slice")
    await ui.capture("5011-37")
    ui.apply("replay5011")
    if not ui.in_movie or not view.player or view.meta.frames!=481 or view.meta.impulses.size()!=2:
        return problem("recorded movie")
    view.playing=false
    view.seek(view.duration*.5)
    var midway=view.meta.order_by_frame[view.sample_index()]
    if midway[0]!=32 or midway[1]!=60 or midway[2]!="ACBABC":
        return problem("between two shifts")
    await ui.capture("5011-replay")
    for j in [240,241,480,0,180,310]:
        view.seek(view.duration*j/480.)
        var expected=1 if j<=240 else 5
        if view.pulse_at().layer!=expected:
            return problem("wrong layer at frame "+str(j))
        var count=0
        for n in 96:
            var gold=view.pieces[n].material_override==view.pulse_materials[1]
            if gold!=(int(view.tags[n].layer)==expected):
                return problem("mislabelled layer in motion")
            count+=int(gold)
        if count!=16:
            return problem("wrong number of selected molecules")
    ui.apply("reference")
    if not s.shifted or ui.in_movie or ui.current!=5:
        return problem("return from movie")
    if ui.available:
        ui.apply("pair_live")
        if not ui.live_now() or ui.active_key!="5011-24" or ui.live.frame.time_fs!=0:
            return problem("original live world")
        ui.live.settings("layer",1)
        ui.live.settings("angle",90)
        if not ui.live.run() or not ui.live.step(82):
            return problem("fresh move")
        ui.apply("reference")
        if not s.shifted or not ui.live.paused:
            return problem("pause to inspect recording")
        ui.apply("pair_live")
        if ui.live.frame.time_fs!=820 or not ui.live.paused or not ui.live.undo():
            return problem("recording replaced live world")
        ui.apply("back_sample")
    ui.apply("switch_field")
    if s.shifted or s.current().name!="5011-0":
        return problem("unrelated field selection")
    print("5011 control and shifted branch, 481 poses, 256 extra slices, 353 FCC and 1 HCP in total")
    return true

func problem(reason):
    printerr("Series check failed   ",reason,"   ",ui.banner)
    return false
