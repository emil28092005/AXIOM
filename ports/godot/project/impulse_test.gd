extends SceneTree

func _initialize():
    var scene=load("res://impulse.gd")
    if not scene or not scene.can_instantiate():
        quit(1)
        return
    var m=scene.new()
    var files:=OS.get_cmdline_user_args()
    if files.is_empty():
        files=PackedStringArray(["res://connected.axq","res://crystal.axq"])
    for filename in files:
        if not m.load_file(filename):
            push_error(m.failure)
            quit(2)
            return
        print("Source ",filename.get_file())
        var start=m.initial
        var control
        for stage in 3:
            if not m.select(stage) or m.source==m.target or m.time!=0:
                quit(3)
                return
            # At zero amplitude the complete trajectories have to be identical.
            m.power=0
            if not run_trial(m) or m.hit or Array(m.track).max()!=0. or m.cloud.checkpoint()!=m.twin.checkpoint():
                quit(4)
                return
            control=m.twin.checkpoint()
            m.hint()
            if not run_trial(m) or not m.hit or m.track.size()!=121 or m.time!=120:
                push_error(m.failure+" reference missed")
                quit(5)
                return
            if m.initial!=start or m.twin.checkpoint()!=control or m.cloud.checkpoint()==control or m.residual>.0001 or m.state.protons!=m.first.protons or m.state.electrons!=m.first.electrons:
                quit(6)
                return
            var saved=m.cloud.checkpoint()
            var path="user://trial-%d.axk"%stage
            if m.save(path)!=OK or FileAccess.get_file_as_bytes(path)!=saved:
                quit(7)
                return
            print("  ",m.source+1," -> ",m.target+1," at 120 fs ",m.track[-1]," A. Max residual ",m.residual)
            if not run_trial(m) or m.cloud.checkpoint()!=saved:
                quit(8)
                return
        if not m.load_file("user://trial-2.axk") or m.time!=0:
            quit(9)
            return
    quit(0)

func run_trial(m)->bool:
    if not m.fire() or m.fire():
        return false
    for i in 120:
        if not m.advance():
            return false
    return m.finished and not m.running and m.time==120
