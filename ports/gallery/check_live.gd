extends SceneTree
const Live=preload("res://live.gd")
const View=preload("res://stage.gd")

func _initialize():
    call_deferred("_test_all")

func _test_all():
    var args=OS.get_cmdline_user_args()
    var path=args[0] if args.size()>0 else OS.get_user_data_dir().path_join("test-"+str(Time.get_ticks_usec()))
    DirAccess.make_dir_recursive_absolute(path)
    var view=View.new()
    root.add_child(view)
    view.initialize()
    var lab=Live.new()
    if not lab.create(Live.defaults()) or not view.open_glb("res://clips/right.glb"):
        printerr(lab.error)
        quit(1)
        return
    lab.attach(view)
    if lab.origin.layer.count(2)!=16 or lab.frame.sequence!="ACABAB" or lab.origin.proton.size()!=192:
        quit(2)
        return
    if lab.world.push(7,90,3) or lab.world.push(2,89,3) or lab.world.read(2).size()!=0:
        quit(3)
        return
    for angle in [90,150]:
        lab.settings("angle",angle)
        lab.goal=0 if angle==90 else 1
        if not lab.run() or not lab.active() or not lab.step(76) or lab.frame.time_fs!=760:
            quit(4)
            return
        lab.run()
        lab.update(.1)
        var checkpoint=path.path_join("partial-"+str(angle)+".axd")
        if not lab.paused or lab.frame.time_fs!=760 or not lab.checkpoint(checkpoint):
            quit(5)
            return
        var position=lab.frame.position
        if not lab.undo() or lab.frame.time_fs!=0 or not lab.restore(checkpoint) or lab.frame.position!=position:
            printerr(lab.error)
            quit(6)
            return
        if not lab.run():
            quit(7)
            return
        while lab.active() and not lab.paused:
            if not lab.step(4):
                printerr(lab.error)
                quit(8)
                return
            for i in 96:
                if view.position_A(i).distance_to(lab.frame.position[i])>.00001:
                    quit(9)
                    return
        if not lab.reached() or lab.frame.time_fs!=2400 or lab.frame.length!=241 or absf(lab.frame.drift_eV)>.00002:
            quit(10)
            return
        if not lab.branch(path.path_join(str(angle))):
            printerr(lab.error)
            quit(11)
            return
        if args.size()>=2:
            var output=path.path_join(str(angle))
            var baseline=args[1].path_join("shift-"+str(angle))
            for file in ["drive.axd","drive.csv","parents.csv","plan.txt"]:
                if not FileAccess.file_exists(baseline.path_join(file)) or FileAccess.get_file_as_bytes(output.path_join(file))!=FileAccess.get_file_as_bytes(baseline.path_join(file)):
                    printerr("Mismatch in ",file)
                    quit(12)
                    return
        print("Godot + AXIOM ",angle,"°   ",lab.frame.sequence,"   hcp ",lab.frame.hcp," fcc ",lab.frame.fcc,"  work ",lab.frame.work_eV," eV")
        if not lab.undo():
            quit(13)
            return
    print("Both live trajectories, all 96 scene objects, pause, recovery and branch output OK")
    quit(0)
