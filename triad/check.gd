extends RefCounted

var dir=""
var tree
var failed=false

func expect(ok,message):
    if not ok:
        failed=true
        printerr("ERROR  ",message)

func frame(name,s):
    if dir=="":
        await tree.process_frame
        return
    for i in 4:await tree.process_frame
    await RenderingServer.frame_post_draw
    expect(tree.root.get_texture().get_image().save_png(dir.path_join(name+".png"))==OK,"saving "+name)
    expect(s.buttons.size()>=6,"panel "+name)
    print("Rendering ",name,"   ",s.buttons.size()," controls")

func run(window,s,args):
    tree=window
    var i=args.find("--save-shots")
    if i>=0:dir=args[i+1]
    expect(s.section==0 and s.mark==330 and s.density,"initial collision")
    expect(s.controls.curves.size()==3 and s.stage.integral>2.999,"density and curves")
    var bridge=s.rec.bridge
    if bridge.core!=null:
        expect(s.forecast()==s.lab.m.result.outcome,"native prediction")
        var state=bridge.initial("HHH",1.8,.5)
        var values=bridge.steps(state,1000)
        expect(values.size()==20000,"native integration")
        var delta=0.
        for j in values.size():delta=maxf(delta,absf(s.lab.f[j+20]-values[j]))
        expect(delta<1e-9,"native frames differ")
        print("Native engine   ",values.size()," values   max abs difference ",delta)
        expect(bridge.steps(PackedFloat64Array(),1).is_empty(),"empty state rejection")
    await frame("collision",s)
    s.execute("swap")
    if bridge.core!=null:expect(s.forecast()=="23","mirrored forecast")
    await frame("forecast",s)
    s.execute("swap")
    s.seek(51.)
    await frame("pair",s)
    s.execute("view.2")
    s.execute("curve")
    s.seek(31.)
    await frame("slice",s)
    s.execute("curve")
    s.execute("view.1")
    s.execute("back")
    s.playing=false
    expect(s.lab.m.direction==-1 and s.lab.m.result.outcome=="free","physical reversal")
    s.seek(63.)
    await frame("reverse",s)
    s.execute("back")
    s.playing=false
    expect(s.lab.m.direction==1,"forward")
    s.seek(100.)
    expect(s.save_scene() and FileAccess.file_exists(s.scene),"GLB")
    s.remaining=0.
    var stored=s.saved
    s.execute("element.5")
    s.execute("go")
    expect(s.lab.m.atoms=="HH" and s.lab.m.result.outcome=="free" and not s.density,"two body control")
    s.seek(32.)
    await frame("two",s)
    expect(s.load_input(stored) and s.density,"AX3 roundtrip")
    s.execute("nav.1")
    expect(s.game.m.result.outcome=="free","simultaneous flight")
    await frame("goal",s)
    for k in 3:
        if k:s.execute("level."+str(k))
        s.execute("hint")
        s.remaining=0.
        s.execute("go")
        expect(not s.success,"failed attempt "+str(k))
        s.adjust_delay(s.LEVELS[k][6])
        s.execute("go")
        expect(s.success,"success "+str(k))
        await frame("win"+str(k),s)
    expect(s.wins.count(true)==3,"level progression")
    s.execute("transfer")
    expect(s.section==0 and s.lab.m.atoms=="HDH","game to studio")
    s.execute("reset")
    print("Triad   collision, reversal, GLB and 3 tasks")
    s.remaining=0.
    s.execute("nav.2")
    expect(s.section==2 and s.match_shot.m.distance==9. and s.overlay_index==1,"wave comparison")
    expect(s.wave.frames[-1][11]>.1 and s.wave.frames[-1][12]>.1,"both channels")
    await frame("wave",s)
    s.execute("mode.7")
    s.seek(45.)
    s.execute("range.2")
    await frame("crossing",s)
    s.execute("case.0")
    s.seek(88.)
    expect(absf(s.wave.frames[-1][11]-s.wave.frames[-1][12])<1e-10,"wave symmetry")
    expect(s.match_shot.m.result.outcome=="free","symmetrical classical flight")
    await frame("symmetric",s)
    s.execute("case.4")
    s.seek(66.)
    await frame("five",s)
    s.execute("go")
    s.modes.launch_delay=3.25
    s.modes.sigma=.27
    await frame("tune",s)
    if "--compute-test" in args:
        s.execute("go")
        expect(s.modes.job>0,"start Vulkan solver")
        var then=Time.get_ticks_msec()
        while s.modes.job>0 and Time.get_ticks_msec()-then<110000:await tree.process_frame
        expect(s.modes.job<=0 and s.wave.delay==3.25 and s.wave.sigma==.27,"interactive GPU")
        s.remaining=0.
        await frame("computed",s)
        print("Vulkan   ",s.modes.finished)
    expect(s.save() and s.load_input(s.saved) and s.section==2,"AXW roundtrip")
    s.remaining=0.
    s.execute("transfer")
    expect(s.lab.m.fs==88 and not s.density,"comparison into lab")
    print("Wave   spontaneous and mirrored channels, custom preparation, saved record")
    s.execute("nav.3")
    expect(s.section==3 and s.atlas.config().lag==.5 and s.atlas.config().energy==1.8,"map initial")
    s.execute("span.0")
    await frame("grid",s)
    s.execute("span.1")
    await frame("map",s)
    s.execute("span.2")
    await frame("fine",s)
    if s.atlas.changed>0:
        s.execute("next")
        await frame("difference",s)
    s.execute("reset")
    s.execute("opposite")
    s.execute("go")
    expect(s.lab.m.fs==800 and s.lab.m.delay==-.5 and s.lab.m.result.outcome=="23","map to experiment")
    s.execute("nav.3")
    s.execute("control")
    expect(s.lab.m.fs==800 and s.lab.m.atoms=="HH" and s.lab.m.result.outcome=="free","two atom comparison")
    s.execute("reset")
    s.execute("nav.4")
    s.remaining=0.
    await frame("origin",s)
    s.execute("order.1")
    await frame("first",s)
    var old=s.lab.m.seed
    s.execute("prepare.0")
    expect(s.lab.m.seed==old+1 and s.lab.m.captures.size()==3,"recapture")
    await frame("new",s)
    s.execute("enter")
    expect(s.section==0 and s.mark==0 and s.playing,"launch from captures")
    s.playing=false
    print("Map and charge history   replayed, recaptured")
    var input=s.base.get_base_dir().path_join("light/data/primary.axl")
    if FileAccess.file_exists(input):
        expect(s.load_input(input) and s.lab.m.has("photons"),"load AXL")
        expect(s.lab.m.result.outcome=="12" and s.lab.m.captures.size()==3,"optical capture")
        s.execute("nav.4")
        s.remaining=0.
        await frame("photons",s)
        s.execute("light")
        expect(FileAccess.file_exists(s.saved),"optical AX3 export")
        s.execute("enter")
        s.execute("back")
        expect(s.lab.m.direction==-1 and s.lab.m.has("photons"),"optical reverse")
        s.execute("back")
        expect(s.lab.m.direction==1 and s.lab.m.has("photons"),"optical forward")
        if s.rec.table("cc-pvtz")>=0:
            s.execute("basis.0")
            expect(s.lab.m.basis=="cc-pvdz" and s.lab.m.has("photons"),"optical change basis")
            s.execute("basis.1")
            expect(s.lab.m.basis=="cc-pvtz" and s.lab.m.has("photons"),"optical restore")
        s.playing=false
        s.execute("go")
        expect(s.lab.m.has("photons"),"optical source re-run")
        print("Photon source   verified in the neutral lab")
    window.quit(2 if failed else 0)
