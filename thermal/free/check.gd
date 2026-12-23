extends RefCounted

var snapshots=""
var failed=false

func check(ok,label):
    if not ok:
        failed=true
        printerr("ERROR  ",label)

func photo(tree,s,name):
    s.refresh()
    for i in 3:await tree.process_frame
    if snapshots!="":
        await RenderingServer.frame_post_draw
        var image=tree.root.get_texture().get_image()
        check(image.save_png(snapshots.path_join(name+".png"))==OK,"saving "+name)
    if s.section<3:
        s.display.series(s)
        check(is_finite(s.display.lower) and is_finite(s.display.upper) and s.display.lower<s.display.upper,"range "+name)
        check(s.display.points.size()==s.system.frames.size(),"plot "+name)
        for sample in s.display.points:
            check(sample.is_finite() and s.PLOT.grow(.5).has_point(sample),"timeline "+name)
    check(s.overflows.is_empty(),"labels")
    print("ok  ",name)

func run(tree,s,args):
    var at=args.find("--save-shots")
    if at>=0:snapshots=args[at+1]
    await photo(tree,s,"sample")
    check(s.current.at==10000 and s.current.largest==96 and s.marker==23,"release readout")
    check(s.root_input()==s.source,"source A")
    s.invoke("start")
    await photo(tree,s,"feed")
    s.invoke("release")
    s.invoke("mode2")
    await photo(tree,s,"neighbors")
    s.invoke("mode1")
    await photo(tree,s,"density")
    s.invoke("demo3")
    await photo(tree,s,"eject")
    s.invoke("demo1")
    await photo(tree,s,"gas")
    s.switch_to(1)
    await photo(tree,s,"game")
    s.switch_to(2)
    check(s.section==2,"quantum")
    if s.section==2:
        await photo(tree,s,"paths")
        s.invoke("demo2")
        s.invoke("cloud_last")
        await photo(tree,s,"separate")
        check(s.root_input()==s.source,"source by quantum CRC")
        s.quantum.source_crc^=5
        check(s.root_input()=="","unrelated quantum record")
        s.quantum.source_crc^=5
    s.switch_to(3)
    await photo(tree,s,"study")
    s.invoke("study1")
    s.invoke("row5011")
    await photo(tree,s,"study_paths")
    s.invoke("qopen")
    check(s.section==2 and s.marker==6 and s.current.largest==95 and s.current.at==5000,"5011 #7 RPMD")
    check(s.root_input().get_file()=="5011-24","trace RPMD 5011")
    await photo(tree,s,"motion5011")
    s.invoke("demo1")
    check(s.qsource=="5011" and s.quantum.marker==6 and abs(s.quantum.speed-500)<.1,"alternate 5011")
    s.invoke("qpick")
    s.invoke("study2")
    s.invoke("choose5003width30")
    await photo(tree,s,"widths")
    s.invoke("setupvariant")
    check(s.section==4 and s.trial.settings==[30,20,800,10,20,1] and s.trial.custom.get_file()=="5003-24","repeat variant")
    s.invoke("default")
    s.trial.choice=0
    s.switch_to(2)
    s.invoke("qdemo")
    s.invoke("demo0")
    s.table.page=0
    s.switch_to(4)
    await photo(tree,s,"setup")
    if "--basic" in args:
        tree.quit(1 if failed else 0)
        return
    s.set_process(false)
    s.invoke("source1")
    s.invoke("group1")
    await photo(tree,s,"source")
    s.invoke("source0")
    s.invoke("gas")
    s.trial.settings[4]=2
    s.invoke("launch")
    check(s.section==0 and s.physics.running,"custom launch")
    s.physics.advance_clock(.016,1000,true)
    s.invoke("play")
    s.physics.poll(true)
    check(not s.physics.running and s.physics.at<s.physics.goal,"pause")
    s.invoke("play")
    finish(s,s.physics)
    s.trial.tick(s,0.)
    check(s.current.at==2000 and s.system.plan.release==0 and FileAccess.file_exists(s.saved),"auto save")
    await photo(tree,s,"own")
    s.invoke("demo0")
    s.invoke("axis2")
    s.invoke("mode2")
    await photo(tree,s,"axes")
    var nearest=s.stages
    var i=-1
    for p in 96:
        var pixel=nearest.screen(nearest.centers[p])
        if nearest.at_point(pixel)==p and p!=s.marker and pixel.y>90.:
            i=p
            for b in [true,false]:
                var event=InputEventMouseButton.new()
                event.button_index=MOUSE_BUTTON_LEFT
                event.position=pixel+s.AREA.position
                event.pressed=b
                s._input(event)
            break
    check(i>=0 and s.marker==i,"screen picking")
    s.yaw+=.15
    s.invoke("focus")
    s.seek(315)
    check(s.marker==i and s.follow and nearest.centers[i].length()<1.e-5,"focus and timeline")
    s.invoke("trace")
    check(s.last_link.size()==4 and s.last_link[3]==str(i+1),"capture trace")
    s.invoke("demo0")
    s.invoke("axis0")
    s.speed=1200
    s.remaining=0.
    s.invoke("fire")
    check(s.physics.running,"apply kick")
    finish(s,s.physics,170)
    await photo(tree,s,"current")
    finish(s,s.physics)
    check(s.current.at==16000 and s.current.largest==95,"flight")
    var ref=s.recorder.new()
    check(ref.load_world(s.base.path_join("data/demo-fast.axu")),"reference")
    check(s.current.r==ref.frames[800].r and s.current.v==ref.frames[800].v,"native propagation")
    s.invoke("save")
    var saved=s.saved
    check(FileAccess.file_exists(saved),"AXU")
    check(s.save_scene() and FileAccess.file_exists(s.scene),"GLB")
    s.invoke("reset")
    check(s.current.at==10000 and s.physics.events.is_empty(),"undo")
    check(s.load_input(saved) and s.physics.frames.back().r==ref.frames[800].r,"reopen")
    check(s.root_input()==s.source,"loose AXU")
    s.invoke("demo2")
    s.remaining=0.
    await photo(tree,s,"weak")
    for j in 3:
        s.select_game(j)
        s.speed=[825,700,800][j]
        s.invoke("fire")
        finish(s,s.game)
        s.result()
        check(s.challenge=="won" and s.high_scores[j]==s.speed,"game "+str(j))
        if j==0:
            s.remaining=0.
            await photo(tree,s,"won")
            s.invoke("retry")
            s.speed=500
            s.invoke("fire")
            finish(s,s.game)
            s.result()
            check(s.challenge=="retained" and s.high_scores[0]==825,"retry")
    s.invoke("copy")
    check(s.section==0 and s.physics.frames.back().r==s.game.frames.back().r,"export attempt")
    check(s.root_input().get_file()=="5011-24","trace exported 5011")
    s.physics.plan.p[11]+=1
    check(s.root_input()=="","mismatched label")
    s.physics.plan.p[11]-=1
    s.remaining=0.
    s.switch_to(2)
    s.invoke("demo2")
    s.seek(168)
    await photo(tree,s,"quantum")
    s.invoke("end")
    check(s.current.largest==95 and s.current.mean>=94 and s.quantum.cloud().size()==12288,"path motion")
    check(s.save_scene() and FileAccess.file_exists(s.scene),"GLB from AXY")
    s.invoke("cloud_first")
    check(s.quantum.at==0 and s.stages.dust.visible,"cloud")
    s.switch_to(3)
    s.invoke("row5012")
    s.invoke("branchfast")
    s.invoke("regenerate")
    check(s.trial.choice==2 and s.section==4,"repeat series")
    s.invoke("default")
    s.invoke("launch")
    check(s.section==0 and s.physics.running,"independent source")
    finish(s,s.physics,20)
    s.physics.pause()
    s.trial.tick(s,0.)
    s.set_process(true)
    print("Vacuum controls, three challenges, GLB and quantum paths complete")
    tree.quit(1 if failed else 0)

func finish(s,w,limit:=100000):
    var i=0
    while (w.pending or w.running) and i<limit:
        w.advance_clock(.016,1000,true)
        i+=10
    check(w.error=="","native "+w.error)
    s.refresh()
