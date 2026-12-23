extends "res://record.gd"

# A complete AXP snapshot contains ALL P x 96 raw path coordinates.
# Read the same records as layers/inspect96.py. Only projection uses floats.
const NAMES=["quench","quantum","hot","4K"]
const PHASE=[2,3,4,7]
const PLANES=[1,16,16,256]
const STEPS=[600,1000,900,1400]
const TEMPERATURE=[9.,21.,60.,4.2]
const START=120
var centers:=PackedVector3Array()
var parents:=[]
var summary:={}
var snap:={}
var slot:=3
var source:=""
var rare:=false
var longest:=0.
var shift0:=Vector3.ZERO
var radii:=PackedFloat64Array()

func reject(reason:String)->bool:
    message=reason
    return false

func ancestry()->bool:
    var names=load_bytes(folder.path_join("parents.csv"),20000).get_string_from_ascii().strip_edges().split("\n",false)
    if names.size()!=97 or names[0]!="id,source,cell,seed,proton_a,proton_b,electron_a,electron_b":
        return false
    var plus={}
    var minus={}
    var seeds={}
    for i in N:
        var row=names[i+1].split(",")
        if row.size()!=8:return false
        for item in row:
            if not item.is_valid_int() or int(item)<=0:return false
        if int(row[0])!=i+1 or int(row[1])!=1+int(i/32.) or int(row[2])!=1+int(i/4.):return false
        var token=int(row[3])
        if i%4==0:
            if seeds.has(token):return false
            seeds[token]=row[2]
        if seeds.get(token)!=row[2]:return false
        for k in range(4,8):
            var id=int(row[k])
            var seen=plus if k<6 else minus
            if int((id-1)/8.)!=int(i/4.) or seen.has(id):return false
            seen[id]=true
        parents.append([int(row[2]),int(row[4]),int(row[5]),int(row[6]),int(row[7])])
    return true

func populate(path:String,requested:int)->bool:
    slot=requested
    folder=path.simplify_path()
    if slot<0 or slot>=NAMES.size() or not ancestry():
        return reject("Нет полной таблицы происхождения частиц.")
    var info=load_bytes(folder.path_join("summary.json"),65536)
    if info.is_empty():return reject("Для обзора дождитесь окончания расчёта при 4,2 K.")
    var meta=JSON.parse_string(info.get_string_from_utf8())
    if not meta is Dictionary or meta.get("molecules")!=96 or not meta.get("states") is Array:
        return reject("Проверьте сводку этого опыта.")
    if not (meta.get("density_kg_m3") is float and 1.<meta.density_kg_m3 and meta.density_kg_m3<400.):
        return reject("В сводке отсутствует плотность.")
    summary=meta
    for v in summary.states:
        if v is Dictionary and v.get("stage")==NAMES[slot]:
            snap=v
    for field in ["fcc","hcp"]:
        if not (snap.get(field) is float and snap[field]>=0. and snap[field]<=96. and floorf(snap[field])==snap[field]):
            return reject("В сводке нет числа окружений.")
    if snap.hcp+snap.fcc>96. or not snap.get("sequence") is String or snap.sequence.length()!=6:
        return reject("Неизвестный формат сводки.")
    source=folder.path_join(NAMES[slot]+".axp")
    state=load_bytes(source,600000)
    beads=PLANES[slot]
    var tail=START+N*24*beads
    if state.size()!=tail+4 or state.slice(0,8).get_string_from_ascii()!="AXPH0001" or state.decode_u32(8)!=PHASE[slot] or state.decode_u32(12)!=beads or crc32(state,tail)!=state.decode_u32(tail):
        return reject("Этот снимок AXP повреждён или не завершён.")
    box=Vector3(state.decode_double(24),state.decode_double(32),state.decode_double(40))
    temperature=state.decode_double(48)
    if state.decode_u64(56)!=STEPS[slot] or not is_equal_approx(temperature,TEMPERATURE[slot]) or not box.is_finite() or box[box.min_axis_index()]<10. or box[box.max_axis_index()]>64.:
        return reject("Проверьте границы и температуру опыта.")
    for i in N:
        var x:=0.
        var y:=0.
        var z:=0.
        for j in beads:
            var a=START+24*(j*N+i)
            var dx=state.decode_double(a)
            var dy=state.decode_double(a+8)
            var dz=state.decode_double(a+16)
            if not (absf(dx)<100. and absf(dy)<100. and absf(dz)<100.):
                return reject("Вне диапазона координат молекулы.")
            x+=dx
            y+=dy
            z+=dz
        centers.append(Vector3(x/beads,y/beads,z/beads))
    origin=center_shift()
    shift0=origin
    trace=[{}]
    final=true
    for i in N:
        var total=0.
        for j in beads:
            total+=position(0,i,j+1).distance_squared_to(centers[i])
        radii.append(sqrt(total/beads))
    return true

func position(_j:int,i:int,s:int=0)->Vector3:
    if s==0:return centers[i]
    var a=START+24*((s-1)*N+i)
    return Vector3(state.decode_double(a),state.decode_double(a+8),state.decode_double(a+16))

func distances(id:int)->Array:
    var r=[]
    for i in N:
        if i==id:continue
        var q=centers[i]-centers[id]
        var d=q-(q/box).round()*box
        r.append([d.length(),i])
    r.sort_custom(func(a,b):return a[0]<b[0])
    return r
