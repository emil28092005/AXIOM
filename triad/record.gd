extends RefCounted

const Check=preload("res://record.gd")
const N=768*128
const BINS=256*256
const BASES=["cc-pvdz","cc-pvtz"]
var crc=Check.new()
var bridge=preload("res://native/triad.gd").new()
var checks={}
var base=""
var cloud_basis=""
var cloud=PackedByteArray()
var rows=PackedInt32Array()
var clipped=false
var output=""

func checksum(bytes,end):
    if bridge.core!=null:return bridge.core.checksum(bytes,end)
    return crc.crc32(bytes,end)

func table(basis):
    if not basis in BASES:return -1
    if not checks.has(basis):
        var path=base.path_join("data/"+basis+".bin")
        if not FileAccess.file_exists(path):return -1
        var b=FileAccess.get_file_as_bytes(path)
        if b.size()!=85069*8:return -1
        checks[basis]=checksum(b,b.size())
    return checks[basis]

func binary(path,maximum):
    if not FileAccess.file_exists(path):return PackedByteArray()
    var f=FileAccess.open(path,FileAccess.READ)
    if not f or f.get_length()>maximum or f.get_length()<112:return PackedByteArray()
    return f.get_buffer(f.get_length())

func valid(b:PackedByteArray,tag:String)->bool:
    var end=b.size()-4
    return end>108 and b.slice(0,8).get_string_from_ascii()==tag and checksum(b,end)==b.decode_u32(end)

func nuclei(b:PackedByteArray)->Dictionary:
    if not valid(b,"AXTR0001"):return {}
    var start=16+b.decode_u32(8)
    var count=b.decode_u32(12)
    if start>65552 or count<11 or count>24001 or b.size()!=start+160*count+4:return {}
    var json=JSON.new()
    if json.parse(b.slice(16,start).get_string_from_utf8())!=OK:return {}
    var m=json.data
    if not m is Dictionary:return {}
    for key in ["basis","table_crc32","atoms","result","direction","energy","delay","per_fs","fs","distance","captures","seed","engine"]:
        if not m.has(key):return {}
    if table(m.basis)!=m.table_crc32 or count!=int(m.fs)*10+1 or not int(m.direction) in [1,-1]:return {}
    if not m.atoms is String or m.atoms.length()<2 or m.atoms.length()>3 or not m.result is Dictionary:return {}
    if not m.result.get("outcome","") in ["free","pending","12","23"]:return {}
    for a in m.atoms:
        if a!="D" and a!="H":return {}
    var f=b.slice(start,b.size()-4).to_float64_array()
    var x0=0.
    var x1=0.
    for i in count:
        var offset=20*i
        for j in m.atoms.length():
            var x=f[offset+3+j]
            if not is_finite(x) or absf(x)>1e6:return {}
            x0=minf(x,x0)
            x1=maxf(x,x1)
    return {"m":m,"count":count,"f":f,"raw":b,"x0":x0,"x1":x1,"fs":int(m.fs)}

func row(data,i):
    return data.f.slice(i*20,i*20+20)

func eligible(data):
    var m=data.m
    return m.atoms=="HHH" and m.energy==1.8 and m.delay==.5 and m.fs==100 and m.distance==7.0 and m.per_fs==200

func density(data)->bool:
    if not eligible(data):return false
    var m=data.m
    if cloud_basis!=m.basis:
        var b=binary(base.path_join("data/"+m.basis+"/density.axe"),50000000)
        if not valid(b,"AXED0001") or b.decode_u32(8)!=table(m.basis) or b.decode_u32(12)!=5 or b.decode_u32(16)!=201:return false
        if b.decode_u32(20)!=768 or b.decode_u32(24)!=128 or b.decode_u32(28)!=2 or b.decode_double(32)!=4.5:return false
        var at=40
        var offsets=PackedInt32Array()
        for i in 201:
            if at+116>b.size()-4:return false
            var n=b.decode_u32(at)
            if n<=112 or n>2*N+1024:return false
            at+=4
            if absf(b.decode_double(at)-.5*i)>1e-8:return false
            offsets.append(at)
            at+=n
        if at!=b.size()-4:return false
        cloud=b
        rows=offsets
        cloud_basis=m.basis
    # Match the entire trajectory. No image may stand in for another collision.
    for i in 201:
        var j=5*(i if m.direction==1 else 200-i)
        for k in 3:
            if not absf(cloud.decode_double(rows[i]+(3+k)*8)-data.f[20*j+3+k])<.00001:return false
    return true

func section(index,direction,projection):
    var at=rows[index if direction==1 else 200-index]
    var block=cloud.slice(at+112,at+cloud.decode_u32(at-4)).decompress(2*N,FileAccess.COMPRESSION_DEFLATE)
    if block.size()!=2*N:return {}
    var start=N if projection else 0
    var texture=Image.create_from_data(768,128,false,Image.FORMAT_L8,block.slice(start,start+N))
    return {"image":texture,"lo":cloud.decode_double(at+8),"hi":cloud.decode_double(at+16),
        "integral":cloud.decode_double(at+(11 if projection else 10)*8)}

func wave(path)->Dictionary:
    var b=binary(path,44000000)
    if not valid(b,"AXQW0001"):return {}
    var basis=""
    var crc_table=b.decode_u32(36)
    for name in BASES:
        if table(name)==crc_table:basis=name
    if basis=="":return {}
    var n=b.decode_u32(8)
    var hz=b.decode_u32(16)
    var count=b.decode_u32(20)
    var stride=b.decode_u32(24)
    var levels=b.decode_u32(28)
    var fs=b.decode_u32(32)
    if not n in [1024,2048] or b.decode_u32(12)!=256 or hz<50 or hz>400 or count>641 or count<2:return {}
    if fs<2 or fs>160 or (count-1)*stride!=fs*hz or levels<2 or levels>32 or stride>2*hz:return {}
    var start=104+8*levels
    var line=(14+2*levels)*8
    if b.size()!=start+count*(line+BINS)+4:return {}
    var p=b.slice(40,start).to_float64_array()
    for x in p:
        if not is_finite(x):return {}
    if p[0]!=-.5 or p[1]<20 or p[1]>52 or p[1]/n>.034 or p[2]!=1./hz:return {}
    if p[3]<.05 or p[3]>2.5 or absf(p[4])>16 or p[5]<.18 or p[5]>.65 or p[6]<7 or p[6]>15:return {}
    for j in levels:
        if p[j+8]<=-6 or p[j+8]>=0 or (j>0 and p[j+8]<=p[j+7]):return {}
    var frames=[]
    var peak=0.
    for i in count:
        var at=start+i*(line+BINS)
        var v=b.slice(at,at+line).to_float64_array()
        for x in v:
            if not is_finite(x):return {}
        if absf(v[0]-float(i*stride)/hz)>1e-8 or absf(v[1]-1.)>1e-7 or v[2]<0 or v[3]<0:return {}
        if absf(v[11]+v[12]+v[13]-1.)>1e-9 or v[13]<-1e-9:return {}
        for j in 2:
            var total=0.
            for k in levels:
                var a=v[14+levels*j+k]
                if a<0:return {}
                total+=a
            if absf(total-v[11+j])>1e-10 or v[11+j]>v[9+j]+1e-8:return {}
        peak=maxf(peak,v[2])
        frames.append(v)
    return {"path":path,"b":b,"line":line,"first":start,"frames":frames,"count":count,"levels":levels,
        "origin":p[0],"length":p[1],"energy":p[3],"delay":p[4],"sigma":p[5],"distance":p[6],"wall":p[7],
        "fs":fs,"n":n,"hz":hz,"basis":basis,"step":float(stride)/hz,"bound":p.slice(8),"edge":peak}

func probability(w,i):
    var offset=w.first+w.line+i*(w.line+BINS)
    return Image.create_from_data(256,256,false,Image.FORMAT_L8,w.b.slice(offset,offset+BINS))

func generate(args:Array):
    output=""
    var lines=[]
    var command=["-B",base.path_join("motion.py"),"--stream","--engine","rust"]
    var code=OS.execute("python3",command+args,lines,true)
    var text="".join(lines).strip_edges()
    if code!=0 or text.length()>5400000:
        output=text.right(180)
        return {}
    return nuclei(Marshalls.base64_to_raw(text))
