extends SceneTree

func _initialize():
    call_deferred("_test")

func _test():
    var scene=load("res://world.tscn").instantiate()
    root.add_child(scene)
    await process_frame
    var initial=scene.game.world.checkpoint()
    scene._click(scene.hud.impulse_button.get_center())
    var trial=scene.impact
    await process_frame
    if not trial or scene.active or not trial.active or not trial.camera.current:
        quit(1)
        return
    var view=trial.dial
    var m=trial.m
    # Cancel an attempted shot and require the complete initial AXK.
    trial._press(view.GO.get_center())
    for i in 12:
        trial._physics_process(.016)
    trial._press(view.RESET.get_center())
    if m.cloud.checkpoint()!=m.initial or m.running:
        quit(2)
        return
    for level in 3:
        if level!=m.level:
            quit(3)
            return
        trial._press(view.first(m.target))
        var fraction=(m.CALIBRATION[level]-m.SPEED_MIN)/(m.SPEED_MAX-m.SPEED_MIN)
        trial._press(view.POWER.position+view.POWER.size*Vector2(fraction,.5))
        trial._press(view.GO.get_center())
        for i in 120:
            trial._physics_process(.016)
        if not m.hit or m.time!=120:
            push_error("On-screen aiming missed")
            quit(4)
            return
        if level<2:
            trial._press(view.GO.get_center())
    var path:="user://молекулы.axk"
    trial._picked(path,false)
    var end=m.cloud.checkpoint()
    if FileAccess.get_file_as_bytes(path)!=end:
        quit(5)
        return
    trial._press(view.BACK.get_center())
    if not scene.camera.current or not scene.active or trial.active or scene.game.world.checkpoint()!=initial:
        quit(6)
        return
    scene._click(scene.hud.impulse_button.get_center())
    if not trial.active or trial.m.cloud.checkpoint()!=end:
        quit(7)
        return
    trial._picked("user://unknown.axq",true)
    if trial.m.cloud.checkpoint()!=end:
        quit(8)
        return
    trial._picked(path,true)
    if trial.m.initial!=end or trial.m.level!=0:
        quit(9)
        return
    print("Impulse controls, three levels, cancellation, AXK export, return to argon and restore passed")
    quit(0)
