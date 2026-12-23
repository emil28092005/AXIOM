extends RefCounted

var tree
var dir=""
var failed=false

func require(value,text):
    if not value:
        printerr("ERROR    ",text)
        failed=true

func picture(s,name,t):
    s.playing=false
    s.remaining=0.
    s.seek(t)
    await tree.process_frame
    if dir=="":return
    await tree.process_frame
    await RenderingServer.frame_post_draw
    var image=tree.root.get_texture().get_image()
    require(image.save_png(dir.path_join(name+".png"))==OK,name)
    print("Frame    ",name)

func run(window,s,args):
    tree=window
    var i=args.find("--save-shots")
    if i>=0:dir=args[i+1]
    require(s.slot==2 and s.shot.m.has("photons") and s.source.counts.photons_in==12,"photon entrance")
    await picture(s,"photons",.66)
    await picture(s,"pairs",2.07)
    await picture(s,"coast",4.72)
    await picture(s,"collision",7.71)
    await picture(s,"bound",s.END)
    require(s.confirmed and s.shot.m.result.outcome=="12" and s.waves.has(2),"bound")
    s.do_action("1")
    await picture(s,"free",s.END)
    require(s.confirmed and s.shot.m.result.outcome=="free" and s.waves.has(1),"free")
    s.do_action("0")
    await picture(s,"mirror",s.END)
    require(s.confirmed and s.shot.m.result.outcome=="23" and s.waves.has(0),"mirror")
    require(s.save(true) and FileAccess.file_exists(s.saved.path_join("shot.glb")),"save")
    if s.saved!="":
        require(s.open_file(s.saved) and s.shot.m.result.outcome=="23","resume")
    s.do_action("game")
    await picture(s,"start",s.START)
    for j in 3:
        s.do_action(str([1,0,2][j]))
        s.do_action("finish")
        require(not s.success,"try again "+str(j))
        s.do_action(str([0,2,1][j]))
        s.do_action("finish")
        require(s.success,"goal "+str(j))
        if j==0:await picture(s,"win",s.END)
        s.do_action("new")
    require(not s.game and s.overflows.is_empty(),"game and viewport")
    print("AXIOM   12 photons, three outcomes, three tasks, save, GLB and replay")
    tree.quit(2 if failed else 0)
