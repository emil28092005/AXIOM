extends RefCounted
# Compact input for the pressure instrument and Cell.update().
const N=96
const HEADER=136
const STRIDE=1244
const MASS=2015.65006446/.602214076
const Reader=preload("res://record.gd")
var reader=Reader.new()
var file:=""
var message:=""
var bytes:=PackedByteArray()
var frames:=0
var beads:=0
var hot:=false
var warm:=0
var steps:=0
var done:=0
var seed_value:=0
var temperature:=0.
var pressure:=0.
var source_crc:=0
var box:=Vector3.ZERO
var shift:=0.
var final:=false
var trace:Array=[]
var means:={}
var offset:=0

func vector(a:int)->Vector3:
    return Vector3(bytes.decode_double(a),bytes.decode_double(a+8),bytes.decode_double(a+16))

func valid_box(v:Vector3)->bool:
    if not v.is_finite() or minf(v.x,minf(v.y,v.z))<10. or maxf(v.x,maxf(v.y,v.z))>25.:
        return false
    var n=N/(v.x*v.y*v.z)
    return n>=.0179999 and n<=.0360001 and absf(v.y/v.x-sqrt(.75))<.00001 and absf(v.z/v.x-sqrt(1.5))<.00001

func read_file(path:String)->bool:
    file=path
    message="Проверьте размер и контрольную сумму AXN"
    bytes=reader.load_bytes(path,14000000)
    var limit=bytes.size()-4
    if limit<HEADER+STRIDE or bytes.slice(0,8).get_string_from_ascii()!="AXNP0001":
        return false
    if bytes.decode_u32(8)!=96 or reader.crc32(bytes,limit)!=bytes.decode_u32(limit):
        return false
    beads=bytes.decode_u32(12)
    temperature=bytes.decode_double(16)
    pressure=bytes.decode_double(24)
    seed_value=bytes.decode_u64(32)
    warm=bytes.decode_u32(40)
    var measured=bytes.decode_u32(44)
    steps=warm+measured
    var stage=bytes.decode_u32(48)
    hot=stage==4
    source_crc=bytes.decode_u32(52)
    done=bytes.decode_u32(56)
    frames=bytes.decode_u32(60)
    offset=HEADER+N*24*beads
    message="В записи неверные условия или длина выборки"
    if not (beads in [16,32,64,128,256] and stage in [4,7] and temperature>=4. and temperature<=20. and pressure>=0. and pressure<=5. and seed_value>0 and seed_value<=9007199254740991):
        return false
    if warm%10 or warm>50000 or measured%10 or measured<10 or measured>50000 or done>steps or done%10:
        return false
    if (frames-1)*10!=done or limit!=offset+frames*STRIDE or not reader.valid_pose(bytes,HEADER,beads*N*3,8):
        return false
    if not valid_box(vector(64)):
        return false
    message="Повреждены координаты или журнал измерений"
    trace.clear()
    var total={"v":0.,"i":0.,"p":0.,"k":0.}
    var last_a:=0
    var last_l:=0
    var samples:=0
    for j in frames:
        var a=offset+j*STRIDE
        var at=bytes.decode_u32(a)
        var accepted=bytes.decode_u32(a+4)
        var limited=bytes.decode_u32(a+8)
        var fcc=bytes.decode_u32(a+12)
        var hcp=bytes.decode_u32(a+16)
        var L=vector(a+20)
        if at!=10*j or accepted<last_a or limited<last_l or accepted+limited>at or accepted+limited-last_a-last_l>10 or hcp+fcc>N or not valid_box(L):
            return false
        last_a=accepted
        last_l=limited
        if not reader.valid_pose(bytes,a+92,N*3,4):
            return false
        var v=bytes.decode_double(a+20)*bytes.decode_double(a+28)*bytes.decode_double(a+36)
        var row={"at":at,"L":L,"a":accepted,"limit":limited,"fcc":fcc,"hcp":hcp,"d":MASS*N/v,"v":v,
                "u":bytes.decode_double(a+44),"k":bytes.decode_double(a+52),"rad":bytes.decode_double(a+60),
                "ic":bytes.decode_double(a+68),"i":bytes.decode_double(a+76),"p":bytes.decode_double(a+84)}
        if not (row.ic>=0 and row.ic<1.00001 and row.i>=0 and row.i<1.00001 and absf(row.p)<=1.e6 and absf(row.k)<=1.e8 and absf(row.u)<=1.e8 and row.rad>=0. and row.rad<1.e4):
            return false
        if at>warm:
            samples+=1
            for key in total:
                total[key]+=row[key]
        trace.append(row)
    if trace.back().L!=vector(64) or last_a!=bytes.decode_u64(120) or last_l!=bytes.decode_u64(128):
        return false
    means.clear()
    if samples>0:
        for key in total:
            means[key]=total[key]/samples
        means.d=N*MASS/means.v
        means.samples=samples
    frame(0)
    # Choose the periodic origin once, only for display. Keep the fractional
    # origin in the same position while the cell changes in size.
    var phase=Vector2.ZERO
    for i in N:
        phase+=Vector2.from_angle(6.*TAU*position(0,i,0).z/box.z)
    shift=(phase.angle()/TAU-.5)/6. if phase.length()>.5*N else 0.
    final=done==steps
    message=""
    return true

func frame(j:int):
    box=trace[j].L

func position(j:int,i:int,s:int=0)->Vector3:
    if s>0 and j==frames-1:
        return vector(HEADER+24*(N*(s-1)+i))
    var a=offset+j*STRIDE+92+12*i
    return Vector3(bytes.decode_float(a),bytes.decode_float(a+4),bytes.decode_float(a+8))

func celled(p:Vector3)->Vector3:
    var r=p-Vector3(0,0,shift*box.z)
    return r-(r/box).round()*box
