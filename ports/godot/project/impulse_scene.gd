extends Node3D
const Model = preload("res://impulse.gd")
const Dial = preload("res://impulse_view.gd")
const SHADER = preload("res://sites.gdshader")
signal return_requested
var m=Model.new()
var dial
var sites:=MultiMesh.new()
var camera:Camera3D
var input_file:="res://connected.axq"
var captures:=""
var demo:=false
var active:=false
var dragging:=0
var remaining:=0.
var frame:=0
var step:=0
var wait_frames:=0
var file_dialog:FileDialog

func _ready():
    if not m.load_file(input_file):
        var why:String=m.failure
        if demo or not m.load_file("res://connected.axq"):
            push_error(why)
            get_tree().quit(4)
            return
        input_file=""
    camera=Camera3D.new()
    camera.projection=Camera3D.PROJECTION_ORTHOGONAL
    camera.keep_aspect=Camera3D.KEEP_HEIGHT
    camera.size=800.
    camera.position=Vector3(640.-Dial.MID.x,Dial.MID.y-400.,1250.)
    camera.far=2500.
    add_child(camera)
    camera.current=true
    var inst:=MultiMeshInstance3D.new()
    var mesh:=SphereMesh.new()
    mesh.radius=1.
    mesh.height=2.
    mesh.radial_segments=40
    mesh.rings=24
    var material:=ShaderMaterial.new()
    material.shader=SHADER
    mesh.material=material
    sites.mesh=mesh
    sites.transform_format=MultiMesh.TRANSFORM_3D
    sites.use_colors=true
    sites.instance_count=32
    inst.multimesh=sites
    add_child(inst)
    var layer:=CanvasLayer.new()
    layer.layer=4
    add_child(layer)
    dial=Dial.new()
    dial.m=m
    dial.mouse_filter=Control.MOUSE_FILTER_IGNORE
    layer.add_child(dial)
    dial.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    _begin()
    if not captures.is_empty():
        DirAccess.make_dir_recursive_absolute(captures)
    if input_file.is_empty():
        _notice("Ошибка файла. Открыт встроенный образец.")
    active=true

func _begin():
    dial.m=m
    dial.previous.clear()
    dial.status=""
    dial.scale_a=clampf(473./m.first.box,12.,55.)
    _render()

func suspend():
    active=false
    dragging=0
    dial.visible=false
    visible=false

func resume():
    visible=true
    dial.visible=true
    camera.current=true
    active=true

func _render():
    for i in 32:
        var v:Vector3=dial.offset(m.state.positions[i],i)
        var r:=Vector2(v.x,v.y).length()
        var size:=clampf(20.+v.z*.016,14.,25.)*clampf((280.-r)/23.,0.,1.)
        var response:float=clampf(m.difference(m.state,m.control,i)*4.,0.,1.)
        var color:=Color("335481").lerp(Dial.BLUE,response)
        if i==m.source or i==m.target:
            # Move only the two markers toward the observer to preserve
            # legibility. Orthographic x, y still use the full 3D projection.
            v.z=580.
            size=26.
            color=Dial.GOLD if i==m.source else Dial.MINT
        sites.set_instance_transform(i,Transform3D(Basis.IDENTITY.scaled(Vector3.ONE*maxf(.001,size)),v))
        sites.set_instance_color(i,color.srgb_to_linear())
    dial.queue_redraw()

func _notice(label:String):
    dial.status=label
    remaining=3.3

func _reset():
    if m.finished:
        dial.previous=m.track.duplicate()
    m.reset()
    _render()

func _go():
    if m.running:
        return
    if m.hit:
        m.select((m.level+1)%3)
        _begin()
        return
    if m.finished:
        _reset()
    if not m.fire():
        _notice("Недопустимый удар")
    _render()

func _aim(pos:Vector2):
    if m.running:
        return
    if m.finished:
        _reset()
    if dragging==1:
        var d:Vector2=pos-dial.first(m.source)
        if d.length()>5.:
            m.angle=atan2(-d.y,d.x)
    elif dragging==2:
        var f:=clampf((pos.x-Dial.POWER.position.x)/Dial.POWER.size.x,0.,1.)
        m.power=snappedf(lerpf(m.SPEED_MIN,m.SPEED_MAX,f),.0001)

func _hint():
    if m.running or m.hit:
        return
    if m.finished:
        _reset()
    m.hint()
    _notice("Угол и сила выставлены" if m.attempts>0 else "Направление выставлено. Подберите силу.")

func _press(pos:Vector2):
    if Dial.BACK.has_point(pos):
        return_requested.emit()
    elif Dial.RESET.has_point(pos):
        _reset()
    elif not m.running:
        if Dial.GO.has_point(pos):
            _go()
        elif Dial.HINT.has_point(pos):
            _hint()
        elif Dial.IMPORT.has_point(pos) or Dial.SAVE.has_point(pos):
            _dialog(Dial.IMPORT.has_point(pos))
        elif Dial.POWER.grow(6).has_point(pos):
            dragging=2
            _aim(pos)
        elif pos.distance_to(Dial.MID)<300:
            dragging=1
            _aim(pos)

func _dialog(reading:bool):
    if demo or m.running or file_dialog:
        return
    var d:=FileDialog.new()
    d.access=FileDialog.ACCESS_FILESYSTEM
    d.file_mode=FileDialog.FILE_MODE_OPEN_FILE if reading else FileDialog.FILE_MODE_SAVE_FILE
    d.title="Открыть образец" if reading else "Сохранить движение"
    d.add_filter("*.axq,*.axk" if reading else "*.axk","AXIOM")
    d.ok_button_text="Открыть" if reading else "Сохранить"
    d.get_cancel_button().text="Отмена"
    file_dialog=d
    add_child(d)
    dragging=0
    var docs:=OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS)
    if DirAccess.dir_exists_absolute(docs):
        d.current_dir=docs
    if not reading:
        d.current_file="Импульс.axk"
    d.file_selected.connect(_picked.bind(reading))
    d.canceled.connect(_close_dialog)
    d.popup_centered_ratio(.68)

func _close_dialog():
    if file_dialog:
        file_dialog.queue_free()
        file_dialog=null

func _picked(path:String,reading:bool):
    _close_dialog()
    if reading:
        var other=Model.new()
        if not other.load_file(path):
            _notice("Ошибка файла. Текущий опыт сохранён.")
            return
        input_file=path
        m=other
        _begin()
        _notice("Новый образец готов")
    else:
        if path.get_extension().to_lower()!="axk":
            path+=".axk"
        _notice("Движение сохранено" if m.save(path)==OK else "Ошибка записи AXK")

func _input(e):
    if not active or file_dialog:
        return
    if e is InputEventKey and e.pressed and e.keycode==KEY_ESCAPE:
        if demo:
            get_tree().quit()
        else:
            get_viewport().set_input_as_handled()
            return_requested.emit()
        return
    if demo:
        return
    if e is InputEventMouseButton and e.pressed and e.button_index in [MOUSE_BUTTON_WHEEL_UP,MOUSE_BUTTON_WHEEL_DOWN] and not m.running:
        if m.finished:
            _reset()
        m.tilt+=.105 if e.button_index==MOUSE_BUTTON_WHEEL_UP else -.105
        m.orient()
        _render()
        _notice("Поворот плоскости удара вокруг A и B")
    elif e is InputEventMouseButton and e.button_index==MOUSE_BUTTON_LEFT:
        if e.pressed:
            _press(e.position)
        else:
            dragging=0
    elif e is InputEventMouseMotion and dragging:
        _aim(e.position)
    elif e is InputEventScreenTouch:
        if e.pressed:
            _press(e.position)
        else:
            dragging=0
    elif e is InputEventScreenDrag and dragging:
        _aim(e.position)
    elif e is InputEventKey and e.pressed:
        if e.physical_keycode==KEY_R and not e.echo:
            _reset()
        if m.running:
            return
        if e.keycode in [KEY_LEFT,KEY_RIGHT,KEY_UP,KEY_DOWN]:
            if m.finished:
                _reset()
            var unit:=1. if e.shift_pressed else 3.
            var increment:=.0001 if e.shift_pressed else .0005
            m.angle+=deg_to_rad(unit*(float(e.keycode==KEY_LEFT)-float(e.keycode==KEY_RIGHT)))
            m.power=clampf(m.power+increment*(float(e.keycode==KEY_UP)-float(e.keycode==KEY_DOWN)),m.SPEED_MIN,m.SPEED_MAX)
        elif not e.echo:
            if e.keycode in [KEY_SPACE,KEY_ENTER]:
                _go()
            elif e.physical_keycode==KEY_H:
                _hint()
            elif e.ctrl_pressed and e.physical_keycode in [KEY_O,KEY_S]:
                _dialog(e.physical_keycode==KEY_O)

func _physics_process(_dt):
    if not active or not m.running:
        return
    if not m.advance():
        _reset()
        _notice("Расчёт прерван. Уменьшите скорость.")
    _render()

func _process(dt):
    if not active:
        return
    dial.pointer=dial.get_local_mouse_position()
    dial.clock=fmod(dial.clock+dt,1024.)
    if remaining>0.:
        remaining-=dt
        if remaining<=0.:
            dial.status=""
    dial.queue_redraw()
    if demo:
        _play()

func _capture(name:String):
    if captures.is_empty():
        return
    await RenderingServer.frame_post_draw
    var img:=get_viewport().get_texture().get_image()
    var result:=img.save_png(captures.path_join(name+".png"))
    if result!=OK:
        push_error(error_string(result))
        get_tree().quit(4)

# Keep full precision impulses for a replay of every recorded point in the SDK.
func _save_trial()->bool:
    if captures.is_empty():
        return true
    if m.save(captures.path_join("shot-%d.axk"%m.level))!=OK:
        return false
    var delta:Vector3=m.shot()
    var record:={"source":m.source+1, "target":m.target+1, "duration_fs":m.DURATION,
        "delta_A_fs":[delta.x,delta.y,delta.z], "goal_A":[m.minimum,m.maximum],
        "displacement_A":Array(m.track), "max_residual_eV":m.residual}
    var file:=FileAccess.open(captures.path_join("shot-%d.json"%m.level),FileAccess.WRITE)
    if not file:
        return false
    file.store_string(JSON.stringify(record,"  ",true,true)+"\n")
    file.flush()
    return file.get_error()==OK

func _play():
    frame+=1
    if frame>1800:
        push_error("Impulse demonstration timed out")
        get_tree().quit(7)
        return
    if step==0:
        if frame==12:
            _capture("01-start")
        if frame==70:
            _press(Dial.GO.get_center())
            step=1
    elif step==1 and m.finished:
        _capture("02-first")
        step=5
        wait_frames=frame
    elif step==5 and frame-wait_frames>60:
        _reset()
        step=2
        wait_frames=frame
    elif step==2:
        var q:=clampf(float(frame-wait_frames)/62.,0.,1.)
        m.angle=lerp_angle(m.angle,m.guide,q)
        m.power=lerpf(m.power,m.CALIBRATION[m.level],q)
        if frame-wait_frames==78:
            _capture("03-aim-%d"%m.level)
        if frame-wait_frames>=102:
            _press(Dial.GO.get_center())
            step=3
    elif step==3:
        if m.time==90:
            _capture("04-motion-%d"%m.level)
        if m.finished:
            if not m.hit:
                push_error("Impulse missed calibration")
                get_tree().quit(5)
                return
            _capture("05-done-%d"%m.level)
            print("Impulse level ",m.level+1," measured ",m.track[-1]," A, max residual ",m.residual," eV")
            if not _save_trial():
                get_tree().quit(6)
                return
            step=4
            wait_frames=frame
    elif step==4 and frame-wait_frames>76:
        if m.level==2:
            print("Impulse UI completed at ",frame," frames")
            get_tree().quit(0)
            return
        _press(Dial.GO.get_center())
        step=2
        wait_frames=frame
