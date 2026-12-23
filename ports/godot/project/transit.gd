extends RefCounted

# A physical puzzle. All positions are read back from AXIOM in angstroms.
# Stage transitions only change the goal. The same sites keep moving.
const SITES := 216
const STEPS := 16
const HOLD := 52
const TEMPS := [26.0, 76.0, 260.0]
const GATES := [Vector2(-0.175, 0.145), Vector2(0.185, -0.16), Vector2.ZERO]
const RADIUS := 0.058
const PUSH := 2

var world
var state: Dictionary
var goal := 0
var held := 0
var control := 0
var aim := Vector2.ZERO
var paused := true
var won := false
var failure := ""
var time_ps := 0.0
var ticks := 0
var save_points: Array[Dictionary] = []
var recording: Array[PackedByteArray] = []
var frame_ticks: Array[int] = []

# The studio reads AXR1 files. Keep the start and decimate older samples
# during long games. Each keyframe contains the full precision native state.
func record() -> void:
    if not recording.is_empty() and frame_ticks.back() == ticks:
        recording.pop_back()
        frame_ticks.pop_back()
    if recording.size() >= 960:
        for i in range(479, 0, -2):
            recording.remove_at(i)
            frame_ticks.remove_at(i)
    recording.append(world.checkpoint())
    frame_ticks.append(ticks)

func export_run(path: String) -> Error:
    record()
    var info := {"name":"Перенос · партия из Godot", "cursor":recording.size()-1,
                 "view":{"yaw":0.0, "pitch":0.0, "zoom":1.0, "color":1, "mode":0, "chart":2}}
    var meta := JSON.stringify(info).to_utf8_buffer()
    var temp := path + ".tmp-" + str(Time.get_ticks_usec())
    var file := FileAccess.open(temp, FileAccess.WRITE)
    if not file:
        return FileAccess.get_open_error()
    file.store_buffer(PackedByteArray([65,88,82,49,13,10,26,10]))
    file.store_32(meta.size())
    file.store_buffer(meta)
    for frame in recording:
        file.store_32(frame.size())
        file.store_buffer(frame)
    file.flush()
    var error := file.get_error()
    file.close()
    if error == OK:
        error = DirAccess.rename_absolute(temp, path)
    if error != OK:
        DirAccess.remove_absolute(temp)
    return error

func _init() -> void:
    if not ClassDB.class_exists("AxiomWorld"):
        GDExtensionManager.load_extension("res://axiom.gdextension")
    if not ClassDB.class_exists("AxiomWorld"):
        failure = "Не удалось загрузить AxiomWorld."
        return
    world = ClassDB.instantiate("AxiomWorld")
    reset()

func reset() -> void:
    if not world:
        return
    failure = ""
    if not world.create_sample(0, 1, SITES, 555):
        fail()
        return
    # Rotate both positions and velocities just once, before the first tick.
    var original: Dictionary = world.data()
    var orientation := Basis(Vector3.UP, .48).rotated(Vector3.RIGHT, .23)
    var pos: PackedVector3Array = original.positions
    var vel: PackedVector3Array = original.velocities
    for i in pos.size():
        pos[i] = orientation * pos[i]
        vel[i] = orientation * vel[i]
    if not world.set_sites(original.ids, pos, vel):
        fail()
        return
    won = false
    goal = 0
    ticks = 0
    held = 0
    control = 0
    aim = Vector2.ZERO
    time_ps = 0.0
    paused = true
    if not world.bath(TEMPS[0], 780.0):
        fail()
        return
    state = world.data()
    save_points.clear()
    recording.clear()
    frame_ticks.clear()
    remember()

func remember() -> void:
    record()
    save_points.append({"bytes":world.checkpoint(), "aim":aim, "ticks":ticks, "control":control})

func retry() -> void:
    if not world or save_points.is_empty():
        return
    var prev: Dictionary = save_points.back()
    if not world.restore(prev.bytes):
        fail()
        return
    goal = save_points.size() - 1
    state = world.data()
    aim = prev.aim
    ticks = prev.ticks
    while not frame_ticks.is_empty() and frame_ticks.back() >= ticks:
        frame_ticks.pop_back()
        recording.pop_back()
    record()
    control = prev.control
    time_ps = state.time * .001
    held = 0
    paused = true
    won = false
    failure = ""

func fail() -> void:
    failure = str(world.error())
    paused = true

func set_control(index: int) -> void:
    if not world or won or index < 0 or index >= TEMPS.size():
        return
    control = index
    if not world.bath(TEMPS[index], 780.0):
        fail()

func center() -> Vector2:
    var p: Vector3 = state.center
    return Vector2(p.x, p.y) / float(state.box)

func aim_at(location: Vector2) -> void:
    if won or not failure.is_empty():
        return
    aim = location.clamp(Vector2(-.34,-.34), Vector2(.34,.34))
    paused = false

func in_gate() -> bool:
    return center().distance_to(GATES[goal]) <= RADIUS

func structure_ok() -> bool:
    if goal == 0:
        return state.ordered >= 97 and state.largest >= 162
    if goal == 1:
        return state.ordered <= 21 and state.largest >= 115
    return state.dense <= 18

func update() -> void:
    if paused or won or not failure.is_empty():
        return
    var length: float = state.box
    # Soft position control through a bounded impulse on all sites, never a
    # teleport. Only the player's cursor position enters this control law.
    var offset: Vector3 = Vector3(aim.x, aim.y, 0) * length - state.center
    var velocity: Vector3 = (offset * .00024).limit_length(.00051)
    var change: Vector3 = ((velocity - state.drift) * .17).limit_length(.000036)
    if change.length() > 0.0000001:
        if world.edit(PUSH, Vector3.ZERO, change.normalized(), length*1.98, change.length()) < 0:
            fail()
            return
    if not world.advance(STEPS):
        fail()
        return
    state = world.data()
    time_ps = state.time * .001
    ticks += 1
    if ticks % 2 == 0:
        record()
    if structure_ok() and in_gate():
        held += 1
    else:
        held = 0
    if held >= HOLD:
        if goal == 2:
            won = true
            paused = true
        else:
            goal += 1
            remember()
            held = 0
