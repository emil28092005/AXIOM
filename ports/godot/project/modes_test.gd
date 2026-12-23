extends SceneTree

func _initialize():
    call_deferred("_test")

func _test():
    var scene = load("res://world.tscn").instantiate()
    root.add_child(scene)
    await process_frame
    var initial = scene.game.world.checkpoint()
    scene._click(scene.hud.spectrum.get_center())
    var scan = scene.probe
    if not scan or not scan.active or not scan.camera.current or scene.active:
        quit(1)
        return
    scan._press(scan.dial.SCAN.position+scan.dial.SCAN.size*scan.m.peak)
    if scan.m.signal_now < scan.m.best*.99:
        quit(2)
        return
    scan._press(scan.dial.HEAT.get_center())
    for i in range(500):
        await create_timer(.02).timeout
        if not scan.heating:
            break
    if scan.heating or scan.m.state.temperature != 60.0:
        quit(3)
        return
    var hot = scan.m.crystal.checkpoint()
    scan._press(scan.dial.RETURN.get_center())
    await process_frame
    if not scene.camera.current or not scene.active or scene.game.world.checkpoint()!=initial:
        quit(4)
        return
    scene._click(scene.hud.spectrum.get_center())
    await process_frame
    if not scan.active or not scan.camera.current or scan.m.crystal.checkpoint()!=hot:
        quit(5)
        return
    scan._press(scan.dial.RESET.get_center())
    if scan.m.state.temperature!=21. or scan.m.crystal.checkpoint()!=scan.m.original:
        quit(6)
        return
    # Cancel an in-flight job before the worker can commit any change.
    scan._press(scan.dial.COMPRESS.get_center())
    scan._cancel()
    if not await finished(scan) or scan.m.crystal.checkpoint()!=scan.m.original:
        quit(7)
        return
    scan._press(scan.dial.RELAX.get_center())
    if not await finished(scan) or scan.m.state.temperature!=12. or scan.m.state.sweeps!=240:
        quit(8)
        return
    var ambient: float = scan.m.state.molar_volume
    scan._press(scan.dial.COMPRESS.get_center())
    if not await finished(scan) or scan.m.state.temperature!=12. or scan.m.state.molar_volume>=ambient:
        quit(9)
        return
    print("At 12 K, molar volume /cm^3/mol ",ambient," at 1 atm -> ",scan.m.state.molar_volume," at 30 MPa")
    print("Both worlds retain their own state, camera and controls")
    quit(0)

func finished(scan) -> bool:
    for i in 2000:
        await create_timer(.02).timeout
        if not scan.heating:
            return true
    return false
