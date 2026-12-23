extends CanvasLayer
signal return_requested
const EchoBoard = preload("res://echo_panel.gd")
const Echo = preload("res://echo.gd")
var m=Echo.new()
var panel
var saved_game
var saved_brush:=0
var alternate:=""
var home_name:=""
var field: TextureRect
var texture: ImageTexture
var mat: ShaderMaterial
var active := false
var demo := false
var captures := ""
var input_file := ""
var dialog: FileDialog
var dragging := false
var previous:=Vector2.ZERO
var phase:=0
var frame:=0
var toast:=0.

func _ready():
    layer=4
    if not m.load_data(input_file if not input_file.is_empty() else "res://isotherm.axv"):
        push_error(m.failure)
        get_tree().quit(4)
        return
    field=TextureRect.new()
    mat=ShaderMaterial.new()
    mat.shader=preload("res://echo_field.gdshader")
    field.material=mat
    field.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
    field.position=EchoBoard.AREA.position
    field.size=EchoBoard.AREA.size
    field.mouse_filter=Control.MOUSE_FILTER_IGNORE
    field.texture_filter=CanvasItem.TEXTURE_FILTER_LINEAR
    add_child(field)
    panel=EchoBoard.new()
    panel.mouse_filter=Control.MOUSE_FILTER_IGNORE
    panel.m=m
    alternate="res://heat.axv" if m.medium.role=="" else "res://isotherm.axv"
    home_name="Своя" if input_file!="" and input_file.get_file() not in ["heat.axv","isotherm.axv"] else ("4,2 K" if m.medium.role=="" else "16 K")
    panel.available="16 K" if m.medium.role=="" else "4,2 K"
    add_child(panel)
    panel.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    _image()
    if not captures.is_empty():
        DirAccess.make_dir_recursive_absolute(captures)
    active=true
    if demo:
        m.shoot(0)

func suspend():
    active=false
    dragging=false
    visible=false

func resume():
    visible=true
    active=true

func _image():
    var img:=Image.create_from_data(Echo.W,Echo.H,false,Image.FORMAT_RGF,m.field().to_byte_array())
    if not texture:
        texture=ImageTexture.create_from_image(img)
        field.texture=texture
    else:
        texture.update(img)
    for i in 3:
        var r: float=m.ranges[i] if not m.sandbox and not m.revealed else -1.
        mat.set_shader_parameter(["range_a","range_b","range_c"][i],Vector3(Echo.BEACONS[i].x,Echo.BEACONS[i].y,r))
    mat.set_shader_parameter("gain",1.3 if m.sandbox else 2.0)

func _save():
    if m.next_channel()!=-1 or m.sandbox:
        return
    if not dialog:
        dialog=FileDialog.new()
        dialog.file_mode=FileDialog.FILE_MODE_SAVE_FILE
        dialog.access=FileDialog.ACCESS_FILESYSTEM
        dialog.title="Сохранить три сигнала"
        dialog.ok_button_text="Сохранить"
        dialog.get_cancel_button().text="Отмена"
        dialog.add_filter("*.csv","CSV")
        dialog.file_selected.connect(_write)
        add_child(dialog)
    var docs:=OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS)
    if DirAccess.dir_exists_absolute(docs):
        dialog.current_dir=docs
    dialog.current_file="Эхо.csv"
    dialog.popup_centered_ratio(.68)

func _write(dest: String):
    if dest.get_extension().to_lower()!="csv":
        dest+=".csv"
    panel.status="Запись сохранена." if m.export_csv(dest)==OK else "Не удалось записать файл."
    toast=3.0

func _slits():
    m.clear()
    panel.brush=0
    for y in range(9,155):
        if abs(y-62)>10 and abs(y-98)>10:
            m.wall(Vector2(96,y),true)
    m.pulse(Vector2(39,80))
    _image()

func _space():
    if m.sandbox or m.listening and not m.revealed:
        m.paused=not m.paused
    elif m.revealed:
        m.new_round()
    elif m.next_channel()<0:
        m.clear()
    else:
        m.shoot(m.next_channel())

func _exchange():
    if not saved_game:
        var second=Echo.new()
        if not second.load_data(alternate):
            panel.status=second.failure
            toast=4.
            return
        saved_game=second
    var prev=m
    m=saved_game
    saved_game=prev
    panel.m=m
    var tool=panel.brush
    panel.brush=saved_brush
    saved_brush=tool
    panel.available=home_name if m.path==alternate else ("16 K" if alternate=="res://heat.axv" else "4,2 K")
    panel.status=""
    dragging=false
    _image()

func _press(pos: Vector2):
    if EchoBoard.SWITCH.has_point(pos):
        _exchange()
        return
    if EchoBoard.RETURN.has_point(pos):
        return_requested.emit()
        return
    if EchoBoard.HUNT.has_point(pos) or EchoBoard.LAB.has_point(pos):
        var lab: bool=EchoBoard.LAB.has_point(pos)
        if lab!=m.sandbox:
            m.sandbox=lab
            panel.brush=0
            panel.status=""
            m.clear()
            if lab:
                _slits()
        _image()
        return
    for i in m.states.size():
        if EchoBoard.PICKS[i].has_point(pos):
            if i!=m.index:
                m.select(i)
                _image()
            return
    if m.sandbox:
        for i in 3:
            if EchoBoard.TOOLS[i].has_point(pos):
                panel.brush=i
                return
        if EchoBoard.MAIN.has_point(pos):
            _slits()
        elif EchoBoard.PAUSE.has_point(pos):
            m.paused=not m.paused
        elif EchoBoard.RESET.has_point(pos):
            m.clear()
        elif EchoBoard.AREA.has_point(pos):
            var p:=EchoBoard.cell(pos)
            if panel.brush==0:
                m.pulse(p)
            else:
                dragging=true
                previous=p
                m.wall(p,panel.brush==1)
        _image()
        return
    if EchoBoard.MAIN.has_point(pos):
        _space()
    elif EchoBoard.CSV.has_point(pos):
        _save()
    elif not m.listening:
        for i in 3:
            if EchoBoard.SIGNALS[i].has_point(pos) or EchoBoard.display_position(Echo.BEACONS[i]).distance_to(pos)<25.:
                m.shoot(i)
                _image()
                return
        if EchoBoard.AREA.has_point(pos):
            m.mark(EchoBoard.cell(pos))
    _image()

func _drag(pos: Vector2):
    if not EchoBoard.AREA.has_point(pos):
        dragging=false
        return
    var p:=EchoBoard.cell(pos)
    var pieces:=ceili(p.distance_to(previous)/3.)
    for j in pieces:
        m.wall(previous.lerp(p,(j+1.)/pieces),panel.brush==1)
    previous=p
    _image()

func _input(e):
    if not active or (dialog and dialog.visible):
        return
    if e is InputEventKey and e.pressed and not e.echo:
        if e.keycode==KEY_ESCAPE:
            if demo:
                get_tree().quit()
            else:
                return_requested.emit()
            get_viewport().set_input_as_handled()
            return
        if demo:
            return
        if e.physical_keycode==KEY_T:
            _exchange()
            get_viewport().set_input_as_handled()
            return
        if e.physical_keycode==KEY_R:
            m.clear()
        if e.ctrl_pressed and e.physical_keycode==KEY_S:
            _save()
        if e.keycode==KEY_SPACE:
            _space()
        if e.keycode>=KEY_1 and e.keycode<=KEY_3:
            if m.sandbox:
                panel.brush=e.keycode-KEY_1
            else:
                m.shoot(e.keycode-KEY_1)
        _image()
    if demo:
        return
    if e is InputEventMouseButton and e.button_index==MOUSE_BUTTON_LEFT:
        dragging=false
        if e.pressed:
            _press(e.position)
    if e is InputEventMouseMotion and dragging:
        _drag(e.position)
    if e is InputEventScreenTouch:
        dragging=false
        if e.pressed:
            _press(e.position)
    if e is InputEventScreenDrag and dragging:
        _drag(e.position)

func _physics_process(_dt):
    if not active or (dialog and dialog.visible):
        return
    var moving: bool=not m.paused and (m.sandbox and m.info.energy_J_m>1.0e-19 or m.listening)
    if moving:
        if not m.advance(3 if m.sandbox or m.revealed else 6):
            push_error(m.failure)
            get_tree().quit(3)
            return
        _image()

func _process(dt):
    if not active:
        return
    panel.clock+=dt
    panel.pointer=panel.get_local_mouse_position() if not demo else Vector2(-1,-1)
    if toast>0.:
        toast-=dt
        if toast<=0.:
            panel.status=""
    panel.queue_redraw()
    if demo:
        _play()

func _capture(name: String):
    if captures.is_empty():
        return
    await RenderingServer.frame_post_draw
    var img:=get_viewport().get_texture().get_image()
    var result:=img.save_png(captures.path_join(name+".png"))
    if result!=OK:
        push_error(error_string(result))
        get_tree().quit(3)

func _play():
    frame+=1
    if phase==0 and m.timer>=165:
        _capture("01-wave")
        phase=1
    if phase in [1,2] and not m.listening:
        _press(EchoBoard.SIGNALS[phase].get_center())
        phase+=1
    if phase==3 and m.channel==2 and m.timer>=307:
        phase=4
        _capture("02-measure")
    if phase==4 and not m.listening:
        frame=0
        phase=5
        _capture("03-ranges")
        if not captures.is_empty() and m.export_csv(captures.path_join("echo.csv"))!=OK:
            get_tree().quit(6)
    if phase==5 and frame>73:
        _press(EchoBoard.display_position(m.estimate))
        if not m.revealed:
            push_error("Echo ranging failed")
            get_tree().quit(5)
            return
        print("Echo target ",m.hidden," measured ",m.estimate," error ",.1*m.estimate.distance_to(m.hidden)," mm")
        phase=6
    if phase==6 and m.timer>=330:
        _capture("04-reflection")
        phase=7
    if phase==7 and m.timer>=495:
        phase=8
        _press(EchoBoard.LAB.get_center())
    if phase==8 and m.info.steps>=306:
        _capture("05-diffraction")
        phase=9
    if phase==9 and m.info.steps>=440:
        phase=10
        _press(EchoBoard.PICKS[m.states.size()-1].get_center())
        _slits()
    if phase==10 and m.info.steps>=199:
        phase=11
        _press(EchoBoard.display_position(Vector2(41,80)))
    if phase==11 and m.info.steps>=307:
        _capture("06-dense")
        phase=12
    if phase==12 and m.info.steps>=502:
        print("Echo UI completed with ",m.states.size()," acoustic media")
        get_tree().quit(0)
    if frame>2000:
        push_error("Echo demonstration timed out")
        get_tree().quit(7)
