extends RefCounted

# A shot and a counterfactual copy share one AXK, including velocities.
# The score measures a change in a different molecule after 120 fs.
const DURATION := 120
const STEP := .25
const LIMITS := [0.20,0.12,0.055]
const CALIBRATION := [.022,.011,.0175]
const SPEED_MAX := .026
const SPEED_MIN := .002
var cloud
var twin
var initial := PackedByteArray()
var state: Dictionary
var control: Dictionary
var first: Dictionary
var challenges: Array[Dictionary] = []
var source := 0
var target := 0
var level := 0
var time := 0
var attempts := 0
var power := .016
var angle := 0.
var basis_x := Vector3.RIGHT
var basis_y := Vector3.UP
var axis := Vector3.FORWARD
var middle := Vector3.ZERO
var guide := 0.
var tilt := .48
var track := PackedFloat32Array()
var trace_source := PackedVector3Array()
var trace_target := PackedVector3Array()
var minimum := 0.
var maximum := 1.
var running := false
var finished := false
var hit := false
var failure := ""
var residual := 0.

func nearest(p:Vector3) -> Vector3:
    var length:float=first.box
    return p - (p/length).round()*length

func difference(a,b,index:int) -> float:
    return nearest(a.positions[index]-b.positions[index]).length()

func load_file(path:String) -> bool:
    var f := FileAccess.open(path,FileAccess.READ)
    if not f or f.get_length()>197212:
        failure="Не удалось открыть образец"
        return false
    return setup(f.get_buffer(f.get_length()),path.get_extension().to_lower()=="axk")

func setup(bytes:PackedByteArray,is_motion:=false) -> bool:
    if not ClassDB.class_exists("AxiomMotion"):
        GDExtensionManager.load_extension("res://axiom.gdextension")
    if not ClassDB.class_exists("AxiomMotion"):
        failure="Нужна библиотека AxiomMotion"
        return false
    cloud=ClassDB.instantiate("AxiomMotion")
    twin=ClassDB.instantiate("AxiomMotion")
    var ready:bool=cloud.restore(bytes) if is_motion else cloud.launch(bytes)
    if not ready:
        failure=cloud.error()
        return false
    initial=cloud.checkpoint()
    first=cloud.data()
    if not twin.restore(initial) or not twin.advance(4*DURATION,STEP,0,0):
        failure=twin.error()
        return false
    var ref_end:Dictionary=twin.data()
    challenges.clear()
    # Find three disjoint close pairs and attainable displacement bands.
    # This calibrates a puzzle for an arbitrary input, never a click test.
    var pairs: Array[Dictionary]=[]
    for i in 32:
        for j in range(i+1,32):
            var d:=nearest(first.positions[j]-first.positions[i])
            pairs.append({"i":i,"j":j,"r":d.length(),"dir":d.normalized()})
    pairs.sort_custom(func(a,b): return a.r<b.r)
    var used: Array[int]=[]
    var trials:=0
    for p in pairs:
        if p.i in used or p.j in used:
            continue
        if trials>=18:
            break
        trials+=1
        if not cloud.restore(initial) or not cloud.kick(p.i+1,p.dir*CALIBRATION[challenges.size()]) or not cloud.advance(4*DURATION,STEP,0,0):
            continue
        var distance:=difference(cloud.data(),ref_end,p.j)
        if distance<.1:
            continue
        p["distance"]=distance
        challenges.append(p)
        used.append(p.i)
        used.append(p.j)
        if challenges.size()==3:
            break
    if challenges.size()!=3:
        failure="Нужно три пары с измеримым откликом. Выберите более плотный образец."
        return false
    return select(0)

func select(index:int) -> bool:
    if index<0 or index>=challenges.size():
        return false
    level=index
    var p=challenges[level]
    source=p.i
    target=p.j
    minimum=p.distance*(1.-LIMITS[level])
    maximum=p.distance*(1.+LIMITS[level])
    # Plane of the cue contains the pair. Pick a perpendicular by projecting
    # a Cartesian axis, then roll the camera to the natural azimuth.
    var d:Vector3=p.dir
    guide=atan2(d.y,d.x)+[.36,-.23,.56][index]
    tilt=.48
    orient()
    middle=first.positions[source]+.5*p.r*d
    angle=guide+[.74,-.63,.88][index]
    power=[.016,.019,.012][index]
    attempts=0
    return reset()

func orient():
    # The wheel rolls the cue plane around the source-target line.
    var d:Vector3=challenges[level].dir
    var side:=Vector3(-d.y,d.x,0)
    if side.length()<.001:
        side=Vector3.RIGHT-d.x*d
    side=side.normalized().rotated(d,tilt)
    basis_x=d*cos(guide)-side*sin(guide)
    basis_y=d*sin(guide)+side*cos(guide)
    axis=basis_x.cross(basis_y)

func reset() -> bool:
    running=false
    time=0
    finished=false
    hit=false
    residual=0.
    failure=""
    if not cloud.restore(initial) or not twin.restore(initial):
        failure=cloud.error()+twin.error()
        return false
    state=cloud.data()
    control=twin.data()
    track=PackedFloat32Array([0.])
    trace_source=PackedVector3Array([first.positions[source]])
    trace_target=PackedVector3Array([first.positions[target]])
    return true

func shot() -> Vector3:
    return power*(basis_x*cos(angle)+basis_y*sin(angle))

func fire() -> bool:
    if running or not reset():
        return false
    if not cloud.kick(source+1,shot()):
        failure=cloud.error()
        return false
    attempts+=1
    state=cloud.data()
    running=true
    return true

func advance() -> bool:
    if not running:
        return false
    if not cloud.advance(4,STEP,0,0) or not twin.advance(4,STEP,0,0):
        failure=cloud.error()+twin.error()
        running=false
        return false
    time+=1
    state=cloud.data()
    control=twin.data()
    trace_source.append(state.positions[source])
    trace_target.append(state.positions[target])
    residual=maxf(residual,maxf(absf(state.balance-first.balance),absf(control.balance-first.balance)))
    var distance:=difference(state,control,target)
    track.append(distance)
    if time==DURATION:
        hit=distance>=minimum and distance<=maximum
        finished=true
        running=false
    return true

func hint():
    angle=guide
    if attempts>0:
        power=CALIBRATION[level]

func save(path:String) -> Error:
    var snapshot:PackedByteArray=cloud.checkpoint()
    if snapshot.size()!=2100:
        return ERR_INVALID_DATA
    var dest:=path+".tmp-"+str(Time.get_ticks_usec())
    var f := FileAccess.open(dest,FileAccess.WRITE)
    if not f:
        return FileAccess.get_open_error()
    f.store_buffer(snapshot)
    f.flush()
    var result:=f.get_error()
    f.close()
    if result==OK:
        result=DirAccess.rename_absolute(ProjectSettings.globalize_path(dest),ProjectSettings.globalize_path(path))
    if result!=OK:
        DirAccess.remove_absolute(ProjectSettings.globalize_path(dest))
    return result
