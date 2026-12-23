extends SceneTree

func _initialize():
    call_deferred("_test")

func _test():
    var script = load("res://echo_scene.gd")
    if not script or not script.can_instantiate():
        quit(1)
        return
    var scene = load("res://world.tscn").instantiate()
    root.add_child(scene)
    await process_frame
    var initial = scene.game.world.checkpoint()
    scene._click(scene.hud.echo_button.get_center())
    var echo_scene = scene.echo_mode
    if not echo_scene or not echo_scene.active or scene.active:
        quit(2)
        return
    var board=echo_scene.panel
    var m=echo_scene.m
    # The label must follow the selected AXV row, even after switching back.
    for index in [0,m.states.size()-1,0]:
        if not m.select(index) or board.sample_label() != ("%.3f см³/моль  ·  256 срезов" % m.states[index].volume).replace(".",","):
            quit(20)
            return
    for i in 3:
        echo_scene._press(board.SIGNALS[i].get_center())
        if not m.listening or m.channel!=i:
            quit(3)
            return
        echo_scene._press(board.MAIN.get_center())
        if not m.paused:
            quit(4)
            return
        echo_scene._press(board.MAIN.get_center())
        m.advance(m.SAMPLES)
        await process_frame
    echo_scene._press(board.display_position(m.estimate))
    if not m.revealed:
        quit(5)
        return
    var before=m.traces[2].duplicate()
    echo_scene._press(board.SWITCH.get_center())
    if echo_scene.m==m or echo_scene.m.medium.T!=16. or board.available!="4,2 K":
        quit(21)
        return
    echo_scene._press(board.PICKS[3].get_center())
    if echo_scene.m.medium.role!="EOS_S":
        quit(22)
        return
    echo_scene._press(board.SWITCH.get_center())
    if echo_scene.m!=m or m.traces[2]!=before or not m.revealed or board.available!="16 K":
        quit(23)
        return
    echo_scene._press(board.LAB.get_center())
    if not m.sandbox or m.info.energy_J_m<=0.:
        quit(6)
        return
    echo_scene._press(board.TOOLS[1].get_center())
    echo_scene._press(Vector2(133,159))
    echo_scene._drag(Vector2(281,159))
    echo_scene._press(board.TOOLS[0].get_center())
    echo_scene._press(Vector2(177,344))
    if board.brush!=0 or m.info.energy_J_m<=0.:
        quit(7)
        return
    echo_scene._press(board.RETURN.get_center())
    await process_frame
    if not scene.active or scene.game.world.checkpoint()!=initial or echo_scene.visible:
        quit(8)
        return
    scene._click(scene.hud.echo_button.get_center())
    if not echo_scene.active or not m.sandbox:
        quit(9)
        return
    echo_scene._press(board.HUNT.get_center())
    if m.sandbox or m.revealed or m.next_channel()!=0:
        quit(10)
        return
    print("Echo scene, pause, controls, wall editor and return OK")
    quit(0)
