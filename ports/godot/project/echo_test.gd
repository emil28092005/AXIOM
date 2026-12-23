extends SceneTree

func _initialize():
    var script = load("res://echo.gd")
    if not script or not script.can_instantiate():
        quit(1)
        return
    var m=script.new()
    if not m.load_data():
        push_error(m.failure)
        quit(2)
        return
    var worst:=0.
    for i in m.states.size():
        if not m.select(i):
            quit(3)
            return
        for j in 3:
            if not m.shoot(j):
                quit(4)
                return
            while m.listening:
                if not m.advance(21):
                    push_error(m.failure)
                    quit(5)
                    return
            if m.traces[j].size()!=m.SAMPLES:
                quit(6)
                return
        var distance: float = m.estimate.distance_to(m.hidden)*m.DX
        print("p=",m.medium.pressure," MPa. Echo estimate ",m.estimate," error ",distance," mm")
        worst=maxf(worst,distance)
        if m.mark(Vector2(43,32)) or not m.mark(m.estimate) or not m.revealed:
            quit(7)
            return
        if not m.advance(320) or m.field().size()!=2*m.W*m.H:
            quit(8)
            return
        if m.export_csv("user://echo-test.csv")!=OK:
            quit(9)
            return
    if worst>.2:
        quit(10)
        return
    m.sandbox=true
    if not m.clear() or not m.wall(Vector2(46,45),true) or m.pulse(Vector2(46,45)):
        quit(11)
        return
    if not m.wall(Vector2(46,45),false) or not m.pulse(Vector2(46,45)):
        quit(12)
        return
    if not m.advance(130) or not m.info.energy_J_m>0.:
        quit(13)
        return
    print("Echo: direct subtraction, ranging, CSV, disk, obstacle and pulse OK")
    quit(0)
