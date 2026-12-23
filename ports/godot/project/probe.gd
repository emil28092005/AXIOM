extends RefCounted

# Three reciprocal-space radii. For a conventional 2 x 2 x 2 FCC cell
# these intersect the 111, 200 and 220 families. No target angles are stored.
const SHELLS := [12.,16.,32.]
const W := 128
const H := 64
const THRESHOLD := .87
const DWELL := .72
var crystal
var state: Dictionary
var intensity := PackedFloat32Array()
var aim := Vector2(.56,.41)
var peak := Vector2.ZERO
var signal_now := 0.0
var best := 0.0
var held := 0.0
var score: Array[float] = []
var channel := 0
var complete := false
var failure := ""
var original := PackedByteArray()

func load_file(path: String) -> bool:
    var file := FileAccess.open(path,FileAccess.READ)
    if not file or file.get_length() > 197212:
        failure = "Не удалось открыть AXQ"
        return false
    var data := file.get_buffer(file.get_length())
    return import_sample(data)

func import_sample(data: PackedByteArray) -> bool:
    if not ClassDB.class_exists("AxiomCrystal"):
        GDExtensionManager.load_extension("res://axiom.gdextension")
    if not ClassDB.class_exists("AxiomCrystal"):
        failure = "Нужна библиотека AxiomCrystal"
        return false
    var candidate = ClassDB.instantiate("AxiomCrystal")
    if not candidate.restore(data):
        failure = candidate.error()
        return false
    crystal = candidate
    original = data
    reset()
    return failure.is_empty()

func reset():
    if not crystal.restore(original):
        failure = crystal.error()
        return
    restart()

func restart():
    state = crystal.data()
    score.clear()
    aim = Vector2(.56,.41)
    channel = 0
    complete = false
    failure = ""
    measure()

func measure():
    held = 0
    intensity = crystal.angular_map(sqrt(SHELLS[channel]),W,H)
    if intensity.size()!=W*H:
        failure = crystal.error()
        return
    best = 0
    for i in intensity.size():
        if intensity[i] > best:
            best = intensity[i]
            peak = (Vector2(i % W,floori(i/float(W)))+Vector2(.5,.5))/Vector2(W,H)
    aim_at(aim)

func direction() -> Vector3:
    var lon := (aim.x-.5)*TAU
    var lat := (.5-aim.y)*PI
    return Vector3(sin(lon)*cos(lat),sin(lat),cos(lon)*cos(lat))

func rotation() -> Basis:
    var lon := (aim.x-.5)*TAU
    var right := Vector3(cos(lon),0,-sin(lon))
    var forward := direction()
    return Basis(right,forward.cross(right),forward).transposed()

func aim_at(point: Vector2):
    aim.x = fposmod(point.x,1.)
    aim.y = clampf(point.y,0.,1.)
    signal_now = crystal.scatter(direction()*sqrt(SHELLS[channel]))
    if signal_now < best*THRESHOLD:
        held = 0

func update(seconds: float) -> void:
    if complete or not failure.is_empty() or best <= 0.0:
        return
    if signal_now < best*THRESHOLD:
        held = 0
        return
    held = minf(DWELL,held+minf(seconds,.05))
    if held >= DWELL:
        score.append(signal_now)
        if channel == 2:
            complete = true
        else:
            channel += 1
            measure()

func save(path: String) -> Error:
    var bytes: PackedByteArray = crystal.checkpoint()
    if bytes.is_empty():
        return ERR_INVALID_DATA
    var tmp := path+".new-"+str(Time.get_ticks_usec())
    var file := FileAccess.open(tmp,FileAccess.WRITE)
    if not file:
        return FileAccess.get_open_error()
    file.store_buffer(bytes)
    file.flush()
    var err := file.get_error()
    file.close()
    if err == OK:
        err = DirAccess.rename_absolute(tmp,path)
    if err != OK:
        DirAccess.remove_absolute(tmp)
    return err
