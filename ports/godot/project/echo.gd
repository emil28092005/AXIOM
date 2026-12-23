extends RefCounted

# A disk of known radius in a homogeneous linear compression model.
# Display the incident field while listening for scattering. The estimator
# never receives the target coordinate. It sees only three sampled signals.
const W := 224
const H := 160
const SPONGE := 16
const DX := .1
const BASE_DT := .025
const SAMPLES := 820
const RADIUS := 8.
const SIGMA := 3.15
const MASS := 2.*1.00782503223
const BEACONS := [Vector2(36,40),Vector2(190,49),Vector2(90,129)]
const FIRST := Vector2(125,85)
const NEG := Vector2(-1,-1)
var dt_us := BASE_DT
var design := []
var states := []
var medium: Dictionary
var index := 0
var live
var empty
var info := {}
var failure := ""
var traces := []
var ranges := [-1.,-1.,-1.]
var peaks := [-1.,-1.,-1.]
var hidden := FIRST
var estimate := NEG
var guess := NEG
var channel := -1
var timer := 0
var listening := false
var revealed := false
var played := 0
var sandbox := false
var paused := false
var round_no := 1
var path := ""

func fail(message: String) -> bool:
    failure = message
    return false

func load_data(file := "res://isotherm.axv") -> bool:
    if not ClassDB.class_exists("AxiomWave"):
        GDExtensionManager.load_extension("res://axiom.gdextension")
    if not ClassDB.class_exists("AxiomWave"):
        return fail("Нужна библиотека с классом AxiomWave")
    var f := FileAccess.open(file, FileAccess.READ)
    if not f or f.get_length()>1000000:
        return fail("Не найдена изотерма")
    var header := f.get_csv_line()
    var needed := ["pressure_target_MPa","beads","molar_cm3","bulk_modulus_MPa"]
    for s in needed:
        if not header.has(s):
            return fail("В файле нет столбца "+s)
    var rows := []
    while f.get_position()<f.get_length():
        var row := f.get_csv_line()
        if row.size()==1 and row[0].is_empty():
            continue
        if row.size()!=header.size():
            return fail("Неверная ширина таблицы")
        for field in needed:
            if not row[header.find(field)].is_valid_float():
                return fail("Не удалось прочитать число")
        var p := row[header.find(needed[0])].to_float()
        var grid := row[header.find(needed[1])].to_float()
        var t := 4.2
        if header.has("temperature_K"):
            var raw := row[header.find("temperature_K")]
            if not raw.is_valid_float():
                return fail("Неверная температура")
            t=raw.to_float()
        var role := ""
        var mass := MASS
        var start := ""
        var origin := ""
        var samples := 0
        if header.has("model"):
            # AXN-derived media are separate from the 4.2 K isotherm.
            for field in ["molar_mass_g_mol","temperature_K","observations","start","crc32"]:
                if not header.has(field):
                    return fail("Неполная строка опыта с давлением")
            role=row[header.find("model")]
            var observations:=row[header.find("observations")]
            var grams:=row[header.find("molar_mass_g_mol")]
            if not observations.is_valid_int() or not grams.is_valid_float():
                return fail("Масса или число измерений")
            mass=grams.to_float()
            samples=observations.to_int()
            start=row[header.find("start")]
            origin=row[header.find("crc32")]
            if not (p>=0. and p<=5. and t>=4. and t<=20.):
                return fail("Вне диапазона NpT")
            if role in ["A","B"]:
                if not (grid in [16.,32.,64.,128.,256.] and absf(mass-MASS)<1.e-8 and start in ["4K","hot"] and samples>=2 and samples<=5000 and origin.length()==8 and origin.is_valid_hex_number(false)):
                    return fail("Проверьте параметры ячейки")
            elif role in ["EOS_T","EOS_S"]:
                if not (grid==0. and absf(mass-2.01588)<1.e-8 and t>=14. and t<=18. and p<=1. and samples==0):
                    return fail("Проверьте параметры уравнения состояния")
            else:
                return fail("Неизвестный источник материала")
            for r in rows:
                if r.role==role:return fail("Повторная метка среды")
        else:
            if t!=4.2:
                return fail("Для исходной изотермы нужны измерения при 4,2 K")
            if grid!=256. or p<=0.:
                continue
        var vol := row[header.find(needed[2])].to_float()
        var b := row[header.find(needed[3])].to_float()
        if not (p<=200. and vol>0. and vol<1000. and b>0. and b<10000.):
            return fail("Недопустимые параметры среды")
        var rho := mass*1000./vol
        var speed := sqrt(b*1.0e6/rho)
        if speed<1. or speed>50000.:
            return fail("Проверьте единицы модуля и объёма")
        # A common dt for the bundled sweep. Imported samples may need a
        # shorter step for CFL stability or a longer acquisition window.
        var dt:=clampf(BASE_DT,.34*1000.*DX/speed,.61*1000.*DX/speed)
        rows.append({"pressure":p,"volume":vol,"bulk":b,"density":rho,"speed":speed,"dt_us":dt,
                "role":role,"T":t,"beads":int(grid),"start":start,"observations":samples,"origin":origin})
    if rows.is_empty() or rows.size()>4:
        return fail("Нужно 1–4 среды из NpT или исходной изотермы")
    path=file
    states=rows
    return select(0)

func select(i: int) -> bool:
    if i<0 or i>=states.size():
        return false
    var fresh = ClassDB.instantiate("AxiomWave")
    var reference = ClassDB.instantiate("AxiomWave")
    for g in [fresh,reference]:
        if not g.create_sample(W,H,SPONGE,DX,states[i].dt_us,states[i].density,states[i].bulk):
            return fail(g.error())
    medium = states[i]
    live = fresh
    empty = reference
    index = i
    dt_us = medium.dt_us
    var keep=design.duplicate() if sandbox else []
    if not clear():
        return false
    for d in keep:
        if not wall(Vector2(d.x,d.y),d.z>0.):
            return false
    return true

func clear() -> bool:
    failure=""
    design.clear()
    for g in [live,empty]:
        if not g.reset(true):
            return fail(g.error())
    if not sandbox and not live.disk(hidden,RADIUS,true):
        return fail(live.error())
    traces=[PackedFloat32Array(),PackedFloat32Array(),PackedFloat32Array()]
    ranges.fill(-1.)
    peaks.fill(-1.)
    channel=-1
    timer=0
    listening=false
    revealed=false
    paused=false
    guess=NEG
    estimate=NEG
    info=live.data()
    return true

func new_round() -> bool:
    round_no+=1
    var next := hidden
    for i in 30:
        next=Vector2(randi_range(76,148),randi_range(51,106))
        if next.distance_to(hidden)>25.:
            break
    hidden=next
    return clear()

func shoot(i: int) -> bool:
    if sandbox or listening or i<0 or i>2:
        return false
    for g in [live,empty]:
        if not g.reset(false) or not g.pulse(BEACONS[i],SIGMA,5000):
            return fail(g.error())
    channel=i
    timer=0
    if not revealed:
        traces[i]=PackedFloat32Array()
        ranges[i]=-1.
        peaks[i]=-1.
        estimate=NEG
        guess=NEG
    paused=false
    listening=true
    info=live.data()
    return true

func next_channel() -> int:
    for i in 3:
        if ranges[i]<0.:
            return i
    return -1

func pulse(pos: Vector2) -> bool:
    if not sandbox:
        return false
    if not live.pulse(pos,SIGMA,5000):
        return false
    paused=false
    info=live.data()
    return true

func wall(pos: Vector2,filled: bool) -> bool:
    if not sandbox:
        return false
    var command:=Vector3(pos.x,pos.y,1. if filled else 0.)
    if not design.is_empty() and design.back()==command:
        return true
    var result: bool=live.disk(pos,4.0,filled)
    if result:
        design.append(command)
    info=live.data()
    return result

static func arrival(line: PackedFloat32Array) -> float:
    var limit := line[0]
    for v in line:
        limit=maxf(limit,v)
    for i in range(1,line.size()-1):
        var a := line[i-1]
        var b := line[i]
        var c := line[i+1]
        if b>limit*.35 and b>a and b>=c:
            return i+1. + .5*(a-c)/(a-2.*b+c)
    return -1.

static func locate(r: Array) -> Vector2:
    var base: Vector2=BEACONS[0]
    var u: Vector2=BEACONS[1]-base
    var v: Vector2=BEACONS[2]-base
    var a: float=.5*(BEACONS[1].length_squared()-base.length_squared()+r[0]*r[0]-r[1]*r[1])
    var b: float=.5*(BEACONS[2].length_squared()-base.length_squared()+r[0]*r[0]-r[2]*r[2])
    return Vector2(a*v.y-u.y*b,b*u.x-v.x*a)/u.cross(v)

func advance(n: int) -> bool:
    if paused:
        return true
    if sandbox:
        if info.energy_J_m>1.0e-19:
            if not live.advance(n):
                return fail(live.error())
            info=live.data()
        return true
    if not listening:
        return true
    n=mini(n,SAMPLES-timer)
    if revealed:
        if not live.advance(n):
            return fail(live.error())
    else:
        var s: Vector2=BEACONS[channel]
        var a: PackedFloat32Array=live.listen(n,int(s.x),int(s.y))
        var b: PackedFloat32Array=empty.listen(n,int(s.x),int(s.y))
        if a.size()!=n or b.size()!=n:
            return fail("Не удалось измерить давление")
        for i in n:
            a[i]-=b[i]
        traces[channel].append_array(a)
    info=live.data()
    timer+=n
    if timer==SAMPLES:
        listening=false
        if not revealed:
            var t := arrival(traces[channel])
            if t<=0:
                return fail("Отражение не найдено")
            peaks[channel]=t*dt_us
            ranges[channel]=.5*t*info.courant+RADIUS
            if next_channel()<0:
                estimate=locate(ranges)
    return true

func mark(pos: Vector2) -> bool:
    if listening or next_channel()!=-1 or revealed or sandbox:
        return false
    guess=pos
    if guess.distance_to(hidden)>RADIUS:
        return false
    revealed=true
    played+=1
    return shoot(0)

func field() -> PackedFloat32Array:
    return live.field() if revealed or sandbox else empty.field()

func export_csv(file: String) -> int:
    var f := FileAccess.open(file,FileAccess.WRITE)
    if not f:
        return FileAccess.get_open_error()
    var labels=PackedStringArray(["time_us","A_Pa","B_Pa","C_Pa","pressure_MPa","density_kg_m3","bulk_MPa"])
    if medium.role!="":
        labels.append_array(PackedStringArray(["model","temperature_K","beads","observations","crc32"]))
    f.store_csv_line(labels)
    for i in SAMPLES:
        var row := PackedStringArray(["%.8f" % ((i+1)*dt_us)])
        for signal_values in traces:
            row.append("%.9f" % signal_values[i] if signal_values.size()>i else "")
        row.append_array(PackedStringArray([str(medium.pressure),str(medium.density),str(medium.bulk)]))
        if medium.role!="":
            row.append_array(PackedStringArray([medium.role,str(medium.T),str(medium.beads),str(medium.observations),medium.origin]))
        f.store_csv_line(row)
    f.flush()
    return f.get_error()
