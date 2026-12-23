extends RefCounted

const STEP=20
const MAX_FS=200000
const AXES=[Vector3.ZERO,Vector3.ZERO,Vector3.RIGHT,Vector3.LEFT,Vector3.UP,Vector3.DOWN,Vector3.BACK,Vector3.FORWARD]
var engine
var plan:={}
var events:=[]
var frames:=[]
var at:=0
var goal:=0
var revision:=0
var pending:=false
var running:=false
var playing:=false
var fraction:=0.
var saved:=""
var error:=""
var dirty:=false
var origin:=""

static func available()->bool:
    if ClassDB.class_exists("AxiomVacuum"):
        return true
    if OS.get_name()!="Linux" or not FileAccess.file_exists("res://native/libaxiom_vacuum_gd.so"):
        return false
    var code=GDExtensionManager.load_extension("res://native/vacuum.gdextension")
    return code==GDExtensionManager.LOAD_STATUS_OK and ClassDB.class_exists("AxiomVacuum")

func load_world(path:String,at_fs:int=-1,release_fs:int=10000,width:=.4,first:=20.,second:=800.,steps:=2)->bool:
    if pending:
        return false
    var w=ClassDB.instantiate("AxiomVacuum")
    if w==null:
        error="Недоступна библиотека AXIOM"
        return false
    if not w.create(path,release_fs,width,first,second,steps):
        error=w.error()
        return false
    revision+=1
    engine=w
    plan=w.info()
    origin=path
    saved=""
    error=""
    playing=false
    running=false
    pending=false
    fraction=0.
    dirty=false
    frames.clear()
    events.clear()
    for i in plan.events:
        events.append(w.event(i))
    for i in 1+int(plan.elapsed/STEP):
        frames.append(w.read(i))
    at=last() if at_fs<0 else clampi(int(at_fs/STEP),0,last())
    goal=last()
    return true

func last()->int:
    return frames.size()-1

func active()->bool:
    return playing or running or pending

func seek(index:int):
    if running or pending:
        return
    at=clampi(index,0,last())
    fraction=0.
    playing=false

func toggle_play():
    if running or pending:
        running=false
        return
    if at==last() and last()<goal:
        dirty=true
        running=true
        return
    if at==last():
        at=0
    fraction=0.
    playing=not playing

func error_if(condition:bool)->bool:
    if condition:
        running=false
        playing=false
        error=engine.error()
    return condition

func save(path:String)->bool:
    if pending or running or error_if(not engine.save_track(path)):
        return false
    saved=path
    dirty=false
    return true

func trim(index:int,clear:bool)->bool:
    if pending or running or index<0 or index>last():
        return false
    playing=false
    if error_if(not engine.trim(index*STEP,clear)):
        return false
    at=index
    revision+=1
    frames.resize(1+index)
    frames[index]=engine.read(index)
    plan=engine.info()
    events.resize(plan.events)
    goal=at
    dirty=true
    saved=""
    return true

func advance(n:int)->bool:
    if pending or running or n<=0 or last()*STEP>=MAX_FS:
        return false
    playing=false
    at=last()
    goal=mini(MAX_FS/STEP,last()+n)
    running=true
    dirty=true
    saved=""
    return true

func hit(molecule:int,speed:float,axis:int,n:int)->bool:
    if pending or running or at*STEP>=MAX_FS or frames[at].count>=256:
        return false
    var f=frames[at]
    if axis<2 and f.r[molecule].distance_to(f.center)<1.e-7:
        error="Укажите направление по оси"
        return false
    if not trim(at,false):
        return false
    var ok
    if axis<2:
        ok=engine.radial(molecule+1,speed if axis==0 else -speed)
    else:
        ok=engine.kick(molecule+1,AXES[axis]*speed)
    if error_if(not ok):
        return false
    plan=engine.info()
    frames[at]=engine.read(at)
    events.append(engine.event(plan.events-1))
    return advance(n)

func poll(wait:bool)->bool:
    if not pending:
        return false
    var state=engine.poll(wait)
    if state==1:
        return false
    pending=false
    if error_if(state<0):
        return true
    plan=engine.info()
    for k in range(frames.size(),int(plan.elapsed/STEP)+1):
        frames.append(engine.read(k))
    at=last()
    if at>=goal:
        running=false
    return true

func advance_clock(dt:float,rate:int,wait:bool)->bool:
    if playing:
        fraction+=dt*rate/STEP
        if fraction<1.:
            return false
        at=mini(last(),at+int(fraction))
        fraction-=floor(fraction)
        if at==last():
            playing=false
        return true
    var changed=poll(wait)
    if running and not pending:
        var n=mini(4 if not wait else 10,goal-at)
        if n>0:
            if error_if(not engine.begin_step(STEP*n)):
                return true
            pending=true
        else:
            running=false
    return changed

func pause():
    playing=false
    running=false
    poll(true)

func nearest(id:int,index:int=-1)->float:
    var r=frames[index].r
    var d:=INF
    for i in 96:
        if i!=id:
            d=minf(d,r[i].distance_to(r[id]))
    return d

func event_at()->Dictionary:
    var n=frames[at].count
    return {} if n==0 else events[n-1]
