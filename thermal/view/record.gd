extends RefCounted
# Compact view of a single run. All positions are read from AXIOM's
# measurements, including the individual beads in the last frame.
const N:=96
const HEADER:=64
const POSE:=4+24*N
const FIELD_NAMES="sweep,measured,K_virial_K,K_thermo_K,U_K,gyration_A2,site_A2,centroid_max_A,outside,I006_centroids,I006_slices,first_shell_max,h,k,l,hcp,fcc,pattern,accept_shift,accept_bridge"
var message:=""
var folder:=""
var temperature:=0.
var density:=0.
var box:=Vector3.ZERO
var beads:=0
var seed_value:=0
var warm:=0
var steps:=0
var state:=PackedByteArray()
var frames:=PackedByteArray()
var trace:Array=[]
var radial:=PackedFloat64Array()
var means:={}
var origin:=Vector3.ZERO
var final:=false
var last_sweep:=-1
var chosen_name:=""
var crc_table:=PackedInt64Array()

func crc32(data:PackedByteArray,last:int)->int:
    if crc_table.is_empty():
        crc_table.resize(256)
        for i in 256:
            var x:int=i
            for b in 8:
                x=(x>>1)^0xedb88320 if (x&1)!=0 else x>>1
            crc_table[i]=x
    var c:int=0xffffffff
    for i in last:
        c=(c>>8)^crc_table[(c^data[i])&255]
    return c^0xffffffff

func load_bytes(path:String,limit:int)->PackedByteArray:
    var file=FileAccess.open(path,FileAccess.READ)
    if file==null or file.get_length()<=0 or file.get_length()>limit:
        return PackedByteArray()
    return file.get_buffer(file.get_length())

func binary(name:String,tag:String,limit:int)->PackedByteArray:
    var b=load_bytes(folder.path_join(name),limit)
    var end=b.size()-4
    if end<HEADER or b.slice(0,8).get_string_from_ascii()!=tag or b.decode_u32(8)!=N or crc32(b,end)!=b.decode_u32(end):
        message="Неполная или повреждённая запись   "+name
        return PackedByteArray()
    return b

func read_header(b:PackedByteArray)->bool:
    if b.size()<HEADER+4:
        return false
    var p=b.decode_u32(12)
    var ratios=Vector3(b.decode_double(16),b.decode_double(24),b.decode_double(32))
    var t=b.decode_double(40)
    var value=b.decode_u64(48)
    var a=b.decode_u32(56)
    var d=b.decode_u32(60)
    if not p in [16,32,64,128,256] or not ratios.is_finite() or not (t>=4. and t<=30.) or value<=0 or value>9007199254740991 or a%10 or d%10 or a>100000 or d<10 or d>100000:
        return false
    if ratios[ratios.min_axis_index()]<12.799 or ratios[ratios.max_axis_index()]>24.:
        return false
    var rho=N/(ratios.x*ratios.y*ratios.z)
    if rho<.019999 or rho>.028001 or absf(ratios.y/ratios.x-sqrt(3.)*.5)>.00001 or absf(ratios.z/ratios.x-sqrt(1.5))>.00001:
        return false
    if beads and (seed_value!=value or t!=temperature or box!=ratios or beads!=p or a!=warm or steps!=d+a):
        return false
    beads=p
    box=ratios
    temperature=t
    seed_value=value
    warm=a
    steps=a+d
    density=rho
    return true

func observation(line:String,sweep:int)->Dictionary:
    var v=line.strip_edges().split(",")
    if v.size()!=20 or not v[0].is_valid_int() or int(v[0])!=sweep or v[1]!=str(int(sweep>warm)):
        return {}
    for i in range(2,20):
        if i==17:
            if v[i].length()!=6 or not v[i].replace("A","").replace("B","").replace("C","").replace("-","").is_empty():
                return {}
            continue
        if i in [6,7,8] and v[i]=="":
            continue
        if not v[i].is_valid_float() or not is_finite(float(v[i])) or absf(float(v[i]))>1.e9:
            return {}
    if not v[15].is_valid_int() or not v[16].is_valid_int() or int(v[15])<0 or int(v[16])<0 or int(v[15])+int(v[16])>N:
        return {}
    for i in [9,10,11,18,19]:
        if float(v[i])<0. or float(v[i])>1.00001:
            return {}
    return {"at":sweep,"k":float(v[2]),"kt":float(v[3]),"u":float(v[4]),"ring":float(v[5]),
            "msd":float(v[6]) if v[6]!="" else -1.,"i":float(v[10]),"ic":float(v[9]),"peak":float(v[11]),
            "hcp":int(v[15]),"fcc":int(v[16]),"pattern":v[17]}

func valid_pose(b:PackedByteArray,a:int,count:int,spacing:int)->bool:
    for i in count:
        var v=b.decode_float(a+i*4) if spacing==4 else b.decode_double(a+i*8)
        if not is_finite(v) or absf(v)>100.:
            return false
    return true

func open(path:String)->bool:
    folder=path
    message="Проверьте размер и формат записей в папке"
    frames=binary("frames.axtv","AXTV0001",47000000)
    if not read_header(frames) or frames.size()!=HEADER+POSE*(1+int(steps/10.))+4:
        return false
    state=binary("last.axt","AXTP0001",600000)
    if not read_header(state) or state.size()!=HEADER+24*N*beads+4 or not valid_pose(state,HEADER,N*3*beads,8):
        return false
    if state.slice(8,HEADER)!=frames.slice(8,HEADER):
        return false
    var text=load_bytes(folder.path_join("run.csv"),12000000).get_string_from_utf8().split("\n",false)
    if text.size()!=2+int(steps/10.) or text[0].strip_edges()!=FIELD_NAMES:
        return false
    var sums={"k":0.,"i":0.,"msd":0.,"ring":0.,"ic":0.}
    var measured=0
    for j in range(text.size()-1):
        var a=HEADER+POSE*j
        var item=observation(text[j+1],10*j)
        if item.is_empty() or frames.decode_u32(a)!=10*j or not valid_pose(frames,a+4,6*N,4):
            return false
        trace.append(item)
        if item.at>warm:
            for k in sums:
                sums[k]+=item[k]
            measured+=1
    for k in sums:
        means[k]=sums[k]/measured
    var bins=load_bytes(folder.path_join("radial.csv"),32000).get_string_from_utf8().split("\n",false)
    if bins.size()!=129 or bins[0].strip_edges()!="r_A,count,uniform_expected,g":
        return false
    for j in 128:
        var row=bins[j+1].strip_edges().split(",")
        if row.size()!=4 or not row[3].is_valid_float() or not (float(row[3])>=0. and float(row[3])<1000.):
            return false
        radial.append(float(row[3]))
    last_sweep=steps
    origin=center_shift()
    message=""
    final=true
    return true

func update(path:String)->bool:
    # While the CPU worker is active it atomically publishes one pose.
    # A slow client may skip messages. The complete journal remains on disk.
    if final:
        return false
    folder=path
    var b=binary("monitor.axt","AXTK0001",8192)
    if b.size()<=HEADER+POSE+4 or not read_header(b):
        return false
    var t=b.decode_u32(HEADER)
    if t<=last_sweep or t>steps or t%10 or not valid_pose(b,HEADER+4,6*N,4):
        return false
    var item=observation(b.slice(HEADER+POSE,b.size()-4).get_string_from_utf8(),t)
    if item.is_empty():
        return false
    if trace.is_empty():
        frames=b.slice(0,HEADER)
    frames.append_array(b.slice(HEADER,HEADER+POSE))
    trace.append(item)
    last_sweep=t
    if trace.size()==1:
        origin=center_shift()
    message=""
    return true

func position(j:int,i:int,s:int=0)->Vector3:
    if s>0 and final and j==trace.size()-1:
        var a=HEADER+24*((s-1)*N+i)
        return Vector3(state.decode_double(a),state.decode_double(a+8),state.decode_double(a+16))
    var a=HEADER+POSE*j+4+12*(i+(N if s>0 else 0))
    return Vector3(frames.decode_float(a),frames.decode_float(a+4),frames.decode_float(a+8))

func center_shift()->Vector3:
    # Keep one origin for the entire recording. Avoid splitting a sheet
    # between opposite faces when a six-layer motif is present.
    var phase=Vector2.ZERO
    for i in N:
        phase+=Vector2.from_angle(6.*TAU*position(0,i).z/box.z)
    return Vector3(0,0,(phase.angle()/TAU-.5)*box.z/6.) if phase.length()>.5*N else Vector3.ZERO

func celled(p:Vector3)->Vector3:
    var q=p-origin
    return q-(q/box).round()*box

func nearest(t:int)->int:
    if final:
        return clampi(roundi(t*.1),0,trace.size()-1)
    var j=trace.size()-1
    while j>0 and trace[j].at>t:
        j-=1
    return j
