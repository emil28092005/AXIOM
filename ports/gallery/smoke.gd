extends SceneTree
func _initialize():
    call_deferred("_test")
func _test():
    var viewport=load("res://stage.gd").new()
    root.add_child(viewport)
    viewport.initialize()
    for path in ["atoms","compression","left","right","open","guided","slice"]:
        var ok=viewport.open_glb("res://clips/"+path+".glb")
        if not ok:
            printerr("Could not read ",path)
            quit(2)
            return
        viewport.seek(viewport.duration*.75)
        viewport.select(1)
        var p=viewport.projected(1)
        print(path," ",viewport.pieces.size()," ",p," ",viewport.position_A(1))
    for arg in OS.get_cmdline_user_args():
        if not viewport.open_glb(arg):
            printerr("Could not read ",arg)
            quit(2)
            return
        viewport.seek(viewport.duration)
        if viewport.meta.mode=="vacuum":
            if viewport.meta.periodic or viewport.meta.largest_group.back()<1:
                quit(3)
                return
            viewport.select(23)
            viewport.tracked=true
            viewport.update_camera()
            if viewport.focus.distance_to(viewport.pieces[23].global_position)>.001:
                quit(4)
                return
        print(arg.get_file(),"  ",viewport.meta.mode,"  ",viewport.meta.frames)
    quit(0)
