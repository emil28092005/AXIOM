extends Node3D
const Transit = preload("res://transit.gd")
const Board = preload("res://board.gd")
const SITE_SHADER = preload("res://sites.gdshader")

var game = Transit.new()
var hud
var sites := MultiMesh.new()
var camera: Camera3D
var render_instance: MultiMeshInstance3D
var probe
var echo_mode
var impact
var pulse := 0.0
var dragging := false
var captures := ""
var screen_step := 0
var active := false
var playback := false
var dialog: FileDialog
var status_for := 0.0
var gallery := ""
var live_pid := -1

func find_gallery() -> String:
    for folder in ["res://../gallery","res://../../gallery"]:
        var exe := ProjectSettings.globalize_path(folder).simplify_path().path_join("open.sh")
        if FileAccess.file_exists(exe):
            return exe
    return ""

func _live96():
    if gallery.is_empty():
        return
    game.paused = true
    dragging = false
    status_for = 4.
    if live_pid > 0 and OS.is_process_running(live_pid):
        hud.status = "Переключитесь в окно «Сдвиг 3D»"
        return
    live_pid = OS.create_process(gallery,["--live96"])
    hud.status = "Сдвиг 3D открыт в отдельном окне" if live_pid>0 else "Не удалось открыть «Сдвиг 3D»"

func _show_save():
    if playback or (dialog and dialog.visible):
        return
    game.paused = true
    dragging = false
    if not dialog:
        dialog = FileDialog.new()
        dialog.file_mode = FileDialog.FILE_MODE_SAVE_FILE
        dialog.access = FileDialog.ACCESS_FILESYSTEM
        dialog.add_filter("*.axr", "AXIOM")
        dialog.title = "Сохранить запись для AXIOM"
        dialog.ok_button_text = "Сохранить"
        dialog.get_cancel_button().text = "Отмена"
        dialog.file_selected.connect(_save)
        add_child(dialog)
    var documents := OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS)
    if DirAccess.dir_exists_absolute(documents):
        dialog.current_dir = documents
    dialog.current_file = "Перенос.axr"
    dialog.popup_centered_ratio(.68)

func _save(path: String):
    if path.get_extension().to_lower() != "axr":
        path += ".axr"
    var result := game.export_run(path)
    hud.status = "Запись сохранена для AXIOM" if result == OK else "Ошибка записи файла"
    status_for = 3.2
var points := PackedVector2Array()

func _ready():
    if not game.failure.is_empty():
        push_error(game.failure)
        get_tree().quit(1)
        return
    camera = Camera3D.new()
    camera.projection = Camera3D.PROJECTION_ORTHOGONAL
    camera.keep_aspect = Camera3D.KEEP_HEIGHT
    var unit: float = game.state.box / Board.SIDE
    camera.size = 800.0 * unit
    camera.position = Vector3((640 - Board.CENTER.x) * unit, (Board.CENTER.y - 400) * unit, 80)
    add_child(camera)
    camera.current = true
    var inst := MultiMeshInstance3D.new()
    var mesh := SphereMesh.new()
    mesh.radius = game.state.spacing * .452
    mesh.height = mesh.radius * 2.0
    mesh.radial_segments = 24
    mesh.rings = 12
    var mat := ShaderMaterial.new()
    mat.shader = SITE_SHADER
    mesh.material = mat
    sites.mesh = mesh
    sites.transform_format = MultiMesh.TRANSFORM_3D
    sites.use_colors = true
    sites.instance_count = game.SITES
    inst.multimesh = sites
    render_instance = inst
    add_child(inst)
    var layer := CanvasLayer.new()
    layer.layer = 2
    add_child(layer)
    hud = Board.new()
    gallery = find_gallery()
    hud.show_layers = not gallery.is_empty()
    hud.match_state = game
    hud.mouse_filter = Control.MOUSE_FILTER_IGNORE
    layer.add_child(hud)
    hud.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    _update_sites()
    var args = OS.get_cmdline_user_args()
    var idx = args.find("--capture")
    if idx >= 0 and args.size() > idx+1:
        captures = args[idx+1]
        DirAccess.make_dir_recursive_absolute(captures)
    playback = args.has("--demo") or not captures.is_empty()
    active = true
    if args.has("--impulse") or args.has("--impulse-demo") or args.has("--impulse-capture"):
        _impulse(args)
    elif args.has("--echo") or args.has("--echo-demo") or args.has("--echo-capture"):
        _echo(args)
    elif args.has("--crystal") or args.has("--probe-demo") or args.has("--probe-capture"):
        _spectrum(args)

func _impulse(args := PackedStringArray()):
    active=false
    game.paused=true
    dragging=false
    render_instance.visible=false
    hud.visible=false
    if impact:
        impact.resume()
        return
    var script = load("res://impulse_scene.gd")
    if not script or not script.can_instantiate():
        push_error("Could not load impulse scene")
        get_tree().quit(4)
        return
    impact=script.new()
    var i=args.find("--impulse")
    if i>=0 and i+1<args.size() and not args[i+1].begins_with("--"):
        impact.input_file=args[i+1]
    var j=args.find("--impulse-capture")
    if j>=0 and j+1<args.size():
        impact.captures=args[j+1]
    impact.demo=args.has("--impulse-demo") or j>=0
    impact.return_requested.connect(_return_to_play)
    add_child(impact)

func _echo(args := PackedStringArray()):
    active=false
    game.paused=true
    dragging=false
    render_instance.visible=false
    hud.visible=false
    if echo_mode:
        echo_mode.resume()
        return
    var script = load("res://echo_scene.gd")
    if not script or not script.can_instantiate():
        push_error("Could not load echo scene")
        get_tree().quit(4)
        return
    echo_mode=script.new()
    var i=args.find("--echo")
    if i>=0 and i+1<args.size() and not args[i+1].begins_with("--"):
        echo_mode.input_file=args[i+1]
    var j=args.find("--echo-capture")
    if j>=0 and j+1<args.size():
        echo_mode.captures=args[j+1]
    echo_mode.demo=args.has("--echo-demo") or j>=0
    echo_mode.return_requested.connect(_return_to_play)
    add_child(echo_mode)

func _spectrum(args := PackedStringArray()):
    if probe:
        active = false
        game.paused = true
        dragging = false
        render_instance.visible = false
        hud.visible = false
        probe.resume()
        return
    var script = load("res://scan.gd")
    if not script or not script.can_instantiate():
        push_error("Could not load spectrum")
        get_tree().quit(4)
        return
    active = false
    game.paused = true
    dragging = false
    render_instance.visible = false
    hud.visible = false
    probe = script.new()
    var i = args.find("--crystal")
    if i>=0 and i+1<args.size() and not args[i+1].begins_with("--"):
        probe.input_file = args[i+1]
    var j = args.find("--probe-capture")
    if j>=0 and j+1<args.size():
        probe.captures = args[j+1]
    probe.demo = args.has("--probe-demo") or j>=0
    probe.return_requested.connect(_return_to_play)
    add_child(probe)

func _return_to_play():
    if impact:
        impact.suspend()
    if probe:
        probe.suspend()
    if echo_mode:
        echo_mode.suspend()
    hud.visible = true
    render_instance.visible = true
    camera.current = true
    active = true

func _update_sites():
    var pos: PackedVector3Array = game.state.positions
    var tags: PackedByteArray = game.state.tags
    for i in pos.size():
        sites.set_instance_transform(i, Transform3D(Basis.IDENTITY, pos[i]))
        var tint: Color = [Board.BLUE, Board.MINT, Board.GOLD][tags[i]]
        sites.set_instance_color(i, tint.srgb_to_linear())

func _physics_process(delta):
    if not active:
        return
    if dialog and dialog.visible:
        return
    if not playback:
        var dx := float(Input.is_physical_key_pressed(KEY_D) or Input.is_key_pressed(KEY_RIGHT)) - float(Input.is_physical_key_pressed(KEY_A) or Input.is_key_pressed(KEY_LEFT))
        var dy := float(Input.is_physical_key_pressed(KEY_W) or Input.is_key_pressed(KEY_UP)) - float(Input.is_physical_key_pressed(KEY_S) or Input.is_key_pressed(KEY_DOWN))
        if dx != 0.0 or dy != 0.0:
            game.aim_at(game.aim + Vector2(dx, dy).normalized() * delta * .46)
    if not game.paused and not game.won:
        var goal: int = game.goal
        game.update()
        if goal != game.goal or game.won:
            hud.flash = 1.0
            points.clear()
        if game.ticks % 3 == 0:
            points.append(Board.map_to_screen(game.center()))
            if points.size() > 45:
                points.remove_at(0)
            hud.trail = points
        _update_sites()

func _process(delta):
    if not active:
        return
    pulse = fmod(pulse + delta, 4096.0)
    hud.clock = pulse
    if status_for > 0:
        status_for -= delta
        if status_for <= 0:
            hud.status = ""
    hud.flash = maxf(hud.flash - delta*1.65, 0)
    hud.pointer = hud.get_local_mouse_position()
    hud.queue_redraw()
    if playback:
        _show_game()

func _show_game():
    if screen_step == 0:
        screen_step = 1
        await get_tree().create_timer(.3).timeout
        await _capture("01-start")
        _click(Board.map_to_screen(game.GATES[0]))
    elif screen_step == 1 and game.goal == 1:
        screen_step = 2
        await _capture("02-delivery")
        _click(hud.selectors[1].get_center())
        _click(Board.map_to_screen(game.GATES[1]))
    elif screen_step == 2 and game.goal == 2:
        screen_step = 3
        await _capture("03-liquid")
        _click(hud.selectors[2].get_center())
        _click(Board.map_to_screen(game.GATES[2]))
    elif screen_step == 3 and game.won:
        screen_step = 4
        await get_tree().create_timer(.43).timeout
        await _capture("04-finish")
        if not captures.is_empty():
            var saved := game.export_run(captures.path_join("transfer.axr"))
            if saved != OK:
                push_error(error_string(saved))
                get_tree().quit(4)
                return
        print("Godot UI completed. Same ", game.state.count, " sites at ", game.time_ps, " ps.")
        get_tree().quit(0)
    elif game.ticks > 2600 or not game.failure.is_empty():
        push_error("Play-through failed")
        get_tree().quit(2)

func _capture(name: String):
    if captures.is_empty():
        return
    await RenderingServer.frame_post_draw
    var image := get_viewport().get_texture().get_image()
    var error := image.save_png(captures.path_join(name + ".png"))
    if error != OK:
        push_error(error_string(error))
        get_tree().quit(3)

func _click(pos: Vector2):
    if hud.show_layers and hud.layers_button.has_point(pos):
        _live96()
    elif hud.impulse_button.has_point(pos):
        _impulse()
    elif hud.echo_button.has_point(pos):
        _echo()
    elif hud.spectrum.has_point(pos):
        _spectrum()
    elif hud.export_button.has_point(pos):
        _show_save()
    elif hud.again.has_point(pos):
        game.retry()
        points.clear()
        hud.trail = points
        _update_sites()
    elif hud.toggle.has_point(pos):
        if game.won:
            game.reset()
            points.clear()
            hud.trail = points
            _update_sites()
        else:
            game.paused = not game.paused
    elif hud.arena.has_point(pos):
        game.aim_at(Board.from_screen(pos))
    else:
        for i in 3:
            if hud.selectors[i].has_point(pos):
                game.set_control(i)

func _input(event):
    if not active or (dialog and dialog.visible):
        return
    if event is InputEventKey and event.pressed and not event.echo:
        if event.keycode == KEY_ESCAPE:
            if game.paused or playback:
                get_tree().quit()
            else:
                game.paused = true
            return
        if playback:
            return
        if event.physical_keycode == KEY_L and hud.show_layers:
            get_viewport().set_input_as_handled()
            _live96()
            return
        if event.physical_keycode == KEY_I:
            get_viewport().set_input_as_handled()
            _impulse()
            return
        if event.physical_keycode == KEY_E:
            get_viewport().set_input_as_handled()
            _echo()
            return
        if event.keycode == KEY_TAB:
            get_viewport().set_input_as_handled()
            _spectrum()
            return
        if event.ctrl_pressed and event.physical_keycode == KEY_S:
            _show_save()
            return
        if event.keycode == KEY_SPACE:
            _click(hud.toggle.get_center())
        if event.physical_keycode == KEY_R:
            _click(hud.again.get_center())
        if event.keycode >= KEY_1 and event.keycode <= KEY_3:
            game.set_control(event.keycode-KEY_1)
    if playback:
        return
    if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
        dragging = event.pressed and hud.arena.has_point(event.position)
        if event.pressed:
            _click(event.position)
    if event is InputEventMouseMotion and dragging:
        game.aim_at(Board.from_screen(event.position))
    if event is InputEventScreenTouch and event.pressed:
        _click(event.position)
