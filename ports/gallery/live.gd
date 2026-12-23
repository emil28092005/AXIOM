extends RefCounted

# A real 96-centre experiment. This controller never reads a drive trajectory
# unless the player explicitly restores an AXD checkpoint.
const ANGLES=[90,150,210,-90,-30,30]
const STRENGTHS=["0,05","0,15","0,40"]
var world
var directory: String
var origin: Dictionary
var frame: Dictionary
var stage
var layer:=2
var angle:=90
var strength:=3
var goal:=0
var paused:=false
var accumulator:=0.
var status:=""
var error:=""
var target_material: StandardMaterial3D
var other_material: StandardMaterial3D
var last_folder:=""
var has_changes:=false
var current_seed:=42

static func available() -> bool:
    if ClassDB.class_exists("AxiomLayers"):
        return true
    if not FileAccess.file_exists("res://native/layers.gdextension") or OS.get_name()!="Linux":
        return false
    if not FileAccess.file_exists("res://native/libaxiom_gallery.so"):
        return false
    var state=GDExtensionManager.load_extension("res://native/layers.gdextension")
    return state==GDExtensionManager.LOAD_STATUS_OK and ClassDB.class_exists("AxiomLayers")

static func defaults():
    var local=ProjectSettings.globalize_path("res://native/sample").simplify_path()
    if FileAccess.file_exists(local.path_join("quench.axp")):
        return local
    var sdk=ProjectSettings.globalize_path("res://../../samples/layers/mix").simplify_path()
    if FileAccess.file_exists(sdk.path_join("quench.axp")):
        return sdk
    return ProjectSettings.globalize_path("res://../../sample/layers/mix").simplify_path()

func fail(reason):
    error=reason
    paused=true
    return false

func create(path:String, seed:int=42) -> bool:
    if not available():
        return fail("Нужна библиотека AxiomLayers")
    var trial=ClassDB.instantiate("AxiomLayers")
    if not trial.create(path,seed):
        return fail(trial.error())
    directory=path
    current_seed=seed
    world=trial
    origin=world.origin()
    current_seed=int(origin.seed)
    has_changes=false
    paused=false
    sync(true)
    return true

func attach(view):
    # Reuse the GLB meshes only. Disconnect the animation before displaying
    # state 0, and replace every position and identity with the native data.
    stage=view
    if stage.player:
        stage.player.stop()
    stage.player=null
    stage.duration=0.
    stage.at=0.
    stage.playing=false
    stage.meta={"mode":"live","box_A":[origin.box.x,origin.box.y,origin.box.z],
                "markers_radius_A":1.055,"metres_per_angstrom":.1}
    stage.frame_view()
    target_material=StandardMaterial3D.new()
    target_material.albedo_color=Color("fdae41")
    target_material.metallic=.18
    target_material.roughness=.27
    other_material=StandardMaterial3D.new()
    other_material.albedo_color=Color("26b5b4")
    other_material.metallic=.09
    other_material.roughness=.32
    for i in 96:
        stage.tags[i]={"molecule":i+1,"cell":floori(i/4.)+1,"layer":origin.layer[i],
            "protons":[origin.proton[i*2],origin.proton[i*2+1]],
            "electrons":[origin.electron[i*2],origin.electron[i*2+1]]}
    tint()
    draw_state()

func tint():
    if stage:
        for i in 96:
            stage.pieces[i].material_override=target_material if origin.layer[i]==layer else other_material

func draw_state():
    if stage:
        for i in 96:
            var v=frame.position[i]
            stage.pieces[i].position=Vector3(v.x,v.z,-v.y)*.1
        stage.update_camera()

func sync(controls=false):
    frame=world.read(-1)
    if frame.is_empty():
        return fail(world.error())
    if controls and frame.current_layer:
        layer=frame.current_layer
        strength=frame.current_strength
        angle=frame.current_angle
        tint()
    draw_state()
    return true

func active():
    return frame.get("remaining",0)>0

func reached():
    return frame.time_fs>0 and not active() and (frame.hcp if goal==0 else frame.fcc)==96

func run() -> bool:
    if active():
        paused=not paused
        return true
    if not world.push(layer,angle,strength):
        return fail(world.error())
    paused=false
    accumulator=0.
    has_changes=true
    return sync()

func step(n:int) -> bool:
    if not active():
        return false
    if not world.advance(mini(frame.remaining,n)):
        return fail(world.error())
    has_changes=true
    return sync()

func update(delta):
    if not active() or paused:
        return
    accumulator=minf(3.,accumulator+delta*36.)
    var ticks=floori(accumulator)
    if ticks>=1:
        accumulator-=ticks
        step(ticks)

func undo() -> bool:
    if frame.length==1 and not active():
        return false
    if not world.undo():
        return fail(world.error())
    paused=false
    has_changes=true
    return sync(true)

func settings(key:String, value:int):
    if active():
        return
    if key=="layer":
        layer=clampi(value,1,6)
    elif key=="angle" and value in ANGLES:
        angle=value
    elif key=="strength":
        strength=clampi(value,1,3)
    tint()

func restore(path:String) -> bool:
    if not world.restore_track(path):
        return fail(world.error())
    origin=world.origin()
    current_seed=int(origin.seed)
    paused=true
    accumulator=0.
    has_changes=false
    return sync(true)

func checkpoint(path:String) -> bool:
    if not world.save_track(path):
        return fail(world.error())
    has_changes=false
    return true

func branch(dir:String) -> bool:
    if active() or frame.length<=1:
        return fail("Сначала завершите сдвиг")
    if not world.branch(dir):
        return fail(world.error())
    last_folder=dir
    has_changes=false
    return true

func output_path(suffix:String) -> String:
    var root=OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS)
    if root.is_empty():
        root=OS.get_user_data_dir()
    var base=root.path_join("AXIOM")
    DirAccess.make_dir_recursive_absolute(base)
    var tag=Time.get_datetime_string_from_system().replace("T","_").replace(":","-")
    return base.path_join("Godot_"+tag+"_"+str(Time.get_ticks_usec())+suffix)
