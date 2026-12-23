extends Node3D
const Probe = preload("res://probe.gd")
const Dial = preload("res://probe_view.gd")
const SHADER = preload("res://sites.gdshader")
signal return_requested
var m = Probe.new()
var dial
var sites := MultiMesh.new()
var clock := 0.
var status_time := 0.
var dragged := 0
var input_file := "res://crystal.axq"
var captures := ""
var demo := false
var file_dialog: FileDialog
var heating: Thread
var job_lock := Mutex.new()
var job_abort := false
var job_done := 0
var job_size := 0
var target_pressure := -1.
var milestone := 0
var ready_at := 0.
var active := false
var demo_start: Vector2
var demo_channel := -1
var start := 0.
var warm = null
var camera: Camera3D

func _ready():
    if not m.load_file(input_file):
        push_error(m.failure)
        if not m.load_file("res://crystal.axq"):
            get_tree().quit(4)
            return
        input_file = ""
    camera = Camera3D.new()
    camera.projection = Camera3D.PROJECTION_ORTHOGONAL
    camera.keep_aspect = Camera3D.KEEP_HEIGHT
    camera.size = 800.
    camera.position = Vector3(246,-1,1250)
    camera.far = 2500.
    add_child(camera)
    camera.current = true
    var inst := MultiMeshInstance3D.new()
    var mesh := SphereMesh.new()
    mesh.radius = 1.
    mesh.height = 2.
    mesh.radial_segments = 48
    mesh.rings = 24
    var material := ShaderMaterial.new()
    material.shader = SHADER
    mesh.material = material
    sites.mesh = mesh
    sites.transform_format = MultiMesh.TRANSFORM_3D
    sites.use_colors = true
    sites.instance_count = 32
    inst.multimesh = sites
    add_child(inst)
    var layer := CanvasLayer.new()
    layer.layer = 3
    add_child(layer)
    dial = Dial.new()
    dial.m = m
    dial.mouse_filter = Control.MOUSE_FILTER_IGNORE
    layer.add_child(dial)
    dial.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    _measure()
    if input_file.is_empty():
        _notice("Ошибка AXQ. Открыт встроенный образец.")
    if not captures.is_empty():
        DirAccess.make_dir_recursive_absolute(captures)
    active = true

func suspend():
    active = false
    dragged = 0
    dial.visible = false
    visible = false

func resume():
    visible = true
    dial.visible = true
    camera.current = true
    active = true

func _notice(label: String):
    dial.status = label
    status_time = 3.0

func _measure():
    dial.calibrate()
    dial.flash = 1.
    _rotate()

func _rotate():
    var basis: Basis = m.rotation()
    var pts: PackedVector3Array = m.state.positions
    var unit: float = 351./m.state.box
    for i in 32:
        var p := basis * pts[i] * unit
        var tint: Color = Dial.GOLD if i<4 and m.state.protons[0]!=0 else Dial.MINT
        tint = tint.lerp(Dial.BLUE,clampf(.27-p.z/660.,0,.68))
        var radius := 31.0
        sites.set_instance_transform(i,Transform3D(Basis.IDENTITY.scaled(Vector3.ONE*radius),p))
        sites.set_instance_color(i,tint.srgb_to_linear())

func _show_file(reading: bool):
    if demo or heating:
        return
    dragged = 0
    file_dialog = FileDialog.new()
    var d = file_dialog
    add_child(d)
    d.file_mode = FileDialog.FILE_MODE_OPEN_FILE if reading else FileDialog.FILE_MODE_SAVE_FILE
    d.access = FileDialog.ACCESS_FILESYSTEM
    d.add_filter("*.axq", "AXIOM")
    d.title = "Открыть образец" if reading else "Сохранить для AXIOM"
    d.ok_button_text = "Открыть" if reading else "Сохранить"
    d.get_cancel_button().text = "Отмена"
    var docs := OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS)
    if DirAccess.dir_exists_absolute(docs):
        d.current_dir = docs
    if not reading:
        d.current_file = "Дифракция.axq"
    d.file_selected.connect(_picked.bind(reading))
    d.canceled.connect(_close_dialog)
    d.popup_centered_ratio(.68)

func _close_dialog():
    if file_dialog:
        file_dialog.queue_free()
        file_dialog = null

func _picked(path: String,reading: bool):
    _close_dialog()
    if reading:
        if m.load_file(path):
            _measure()
            _notice("Образец открыт")
        else:
            _notice("Ошибка AXQ. Сохранён текущий образец.")
            m.failure = ""
    else:
        if path.get_extension().to_lower()!="axq":
            path += ".axq"
        _notice("Образец сохранён" if m.save(path)==OK else "Ошибка записи AXQ")

func _heat_task(sample, pressure: float, count: int) -> bool:
    if not sample.bath(60. if pressure < 0. else 12.):
        return false
    for done in range(0,count,10):
        job_lock.lock()
        var abort := job_abort
        job_lock.unlock()
        if abort:
            return false
        if pressure < 0.:
            if not sample.advance(10):
                return false
        elif sample.isobaric(10,pressure,.042).is_empty():
            return false
        job_lock.lock()
        job_done = done+10
        job_lock.unlock()
    return true

func _cancel():
    job_lock.lock()
    job_abort = true
    job_lock.unlock()

func _heat(pressure := -1.):
    if heating:
        return
    var copy = ClassDB.instantiate("AxiomCrystal")
    if not copy.restore(m.crystal.checkpoint()):
        _notice(copy.error())
        return
    heating = Thread.new()
    target_pressure = pressure
    job_size = 400 if pressure < 0. else 240
    job_abort = false
    job_done = 0
    dial.busy = true
    dial.progress = 0.
    dial.operation = "Нагрев" if pressure < 0. else "Изменение объёма"
    if heating.start(_heat_task.bind(copy,pressure,job_size)) != OK:
        heating = null
        dial.busy = false
        _notice("Ошибка запуска расчёта")
        return
    warm = copy
    _notice("400 проходов Монте-Карло при 60 K" if pressure < 0. else
            ("Охлаждение при 1 атм" if pressure < 1. else "Охлаждение при 30 МПа"))

func _exit_tree():
    if heating and heating.is_started():
        _cancel()
        heating.wait_to_finish()

func _process(delta):
    if not active or file_dialog:
        return
    clock += delta
    dial.clock = clock
    dial.flash = maxf(0.,dial.flash-delta*1.6)
    dial.pointer = dial.get_local_mouse_position()
    dial.queue_redraw()
    if status_time>0:
        status_time -= delta
        if status_time<=0:
            dial.status = ""
    if heating:
        job_lock.lock()
        dial.progress = float(job_done)/job_size
        job_lock.unlock()
        if not heating.is_alive():
            var success = heating.wait_to_finish()
            heating = null
            dial.busy = false
            if job_abort:
                _notice("Отменено. Образец сохранён без изменений.")
            elif success:
                m.crystal = warm
                m.restart()
                _measure()
                _notice("Образец нагрет до 60 K" if target_pressure < 0. else
                        ("12 K  ·  1 атм  ·  240 проходов" if target_pressure < 1. else "12 K  ·  30 МПа  ·  240 проходов"))
            else:
                _notice(warm.error())
            warm = null
        return
    if demo:
        _demo()
    else:
        var shift := Vector2(Input.get_axis("ui_left","ui_right"),Input.get_axis("ui_up","ui_down"))
        if shift.length_squared()>0.:
            m.aim_at(m.aim+shift*Vector2(.14,.28)*delta)
            _rotate()
    var old = m.channel
    m.update(delta)
    if old!=m.channel:
        _measure()

func _press(pos: Vector2):
    if Dial.RETURN.has_point(pos):
        return_requested.emit()
    elif Dial.IMPORT.has_point(pos):
        _show_file(true)
    elif Dial.HEAT.has_point(pos):
        _heat()
    elif Dial.RELAX.has_point(pos):
        _heat(.101325)
    elif Dial.COMPRESS.has_point(pos):
        _heat(30.)
    elif Dial.SAVE.has_point(pos):
        _show_file(false)
    elif Dial.SCAN.has_point(pos):
        m.aim_at((pos-Dial.SCAN.position)/Dial.SCAN.size)
        dragged = 1
        _rotate()
    elif dial.arena.has_point(pos):
        dragged = 2
    elif Dial.AGAIN.has_point(pos):
        if m.complete:
            m.restart()
            _measure()
        else:
            # Give a rough direction, leaving the last adjustment to the player.
            m.aim_at(m.peak+Vector2(.035,.035))
            _rotate()
    elif Dial.RESET.has_point(pos):
        m.reset()
        _measure()

func _input(event):
    if not active or file_dialog or demo:
        return
    if heating:
        if event is InputEventKey and event.pressed and event.keycode == KEY_ESCAPE:
            _cancel()
            get_viewport().set_input_as_handled()
        elif (event is InputEventMouseButton and event.pressed or event is InputEventScreenTouch and event.pressed) and Dial.RESET.has_point(event.position):
            _cancel()
        return
    if event is InputEventKey and event.pressed and not event.echo:
        if event.keycode in [KEY_ESCAPE,KEY_TAB]:
            get_viewport().set_input_as_handled()
            return_requested.emit()
        elif event.physical_keycode==KEY_S and event.ctrl_pressed:
            _show_file(false)
        elif event.physical_keycode==KEY_O and event.ctrl_pressed:
            _show_file(true)
        elif event.physical_keycode==KEY_R:
            _press(Dial.RESET.get_center())
        elif event.physical_keycode==KEY_H:
            _press(Dial.HEAT.get_center())
        elif event.keycode==KEY_1:
            _press(Dial.RELAX.get_center())
        elif event.keycode==KEY_2:
            _press(Dial.COMPRESS.get_center())
    elif event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_LEFT:
        if event.pressed:
            _press(event.position)
        else:
            dragged = 0
    elif event is InputEventMouseMotion and dragged:
        var next = (event.position-Dial.SCAN.position)/Dial.SCAN.size if dragged==1 else m.aim-event.relative*Vector2(1./780.,1./390.)
        m.aim_at(next)
        _rotate()
    elif event is InputEventScreenTouch and event.pressed:
        _press(event.position)

func _snap(name: String):
    if captures.is_empty():
        return
    await RenderingServer.frame_post_draw
    if get_viewport().get_texture().get_image().save_png(captures.path_join(name+".png"))!=OK:
        get_tree().quit(4)

func _demo():
    if clock>32.:
        push_error("Spectrum demo did not finish")
        get_tree().quit(4)
        return
    if m.complete and milestone<4:
        milestone = 4
        ready_at = clock+1.4
        _snap("04-win")
        return
    if milestone == 4:
        if clock>=ready_at:
            if captures.is_empty():
                get_tree().quit(0)
            else:
                milestone = 5
                _press(Dial.HEAT.get_center())
        return
    if milestone==5:
        milestone = 6
        if m.state.temperature != 60. or m.save(captures.path_join("reheated.axq"))!=OK:
            push_error("Heating or AXQ save failed")
            get_tree().quit(5)
            return
        _snap("05-hot")
        print("Crystal after heating ",m.state.bragg," ",m.state.q6)
        ready_at = clock+.4
        return
    if milestone==6:
        if clock>=ready_at:
            get_tree().quit(0)
        return
    if demo_channel!=m.channel:
        demo_channel=m.channel
        start=clock
        demo_start=m.aim
    var t := smoothstep(.45,2.55,clock-start)
    var a: Vector2 = demo_start.lerp(m.peak,t)
    _press(Dial.SCAN.position+a*Dial.SCAN.size)
    dragged=0
    if m.held>.28 and milestone==m.channel:
        milestone+=1
        print("Measured ",milestone,"  I = ",m.signal_now)
        _snap("0%d-peak"%milestone)
