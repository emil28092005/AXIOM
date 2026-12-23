extends RefCounted

const Record=preload("res://record.gd")
const STEP=10
const ROW=96*24
const KB=8.617333262145e-5
var frames:=[]
var initial=PackedVector3Array()
var final=PackedVector3Array()
var source_crc:=0
var source_fs:=0
var marker:=0
var p:=0
var at:=0
var playing:=false
var fraction:=0.
var temperature:=0.
var speed:=0.
var sweeps:=0
var work:=0.
var error:=""
var file:=""

func triple(b:PackedByteArray,j:int)->Vector3:
    return Vector3(b.decode_double(j),b.decode_double(j+8),b.decode_double(j+16))

func array(b:PackedByteArray,j:int,n:int)->PackedVector3Array:
    var points=PackedVector3Array()
    points.resize(n)
    for i in n:
        var v=triple(b,j+i*24)
        if not v.is_finite() or v.length()>600000.:
            return PackedVector3Array()
        points[i]=v
    return points

func load_data(path:String)->bool:
    file=path
    var folder=path.get_base_dir()
    error="Не удалось прочитать траекторию квантовых путей"
    var bytes=FileAccess.open(path,FileAccess.READ)
    if not bytes or bytes.get_length()<88 or bytes.get_length()>12000000:return false
    var b=bytes.get_buffer(bytes.get_length())
    var end=b.size()-4
    var crc=Record.new()
    if b.slice(0,8).get_string_from_ascii()!="AXVY0001" or b.decode_u32(end)!=crc.crc32(b,end):
        return false
    source_crc=b.decode_u32(8)
    source_fs=b.decode_u32(12)
    p=b.decode_u32(16)
    sweeps=b.decode_u32(20)
    temperature=b.decode_double(24)
    var fs=b.decode_u32(40)
    marker=b.decode_u32(56)-1
    speed=triple(b,60).length()
    if not p in [16,32,64,128,256] or marker<0 or marker>=96 or not is_finite(speed) or         fs<10 or fs>20000 or fs%10 or not (temperature>=3 and temperature<=12):
        return false
    var total=1+int(fs/STEP)
    var offset=84+2*total*ROW
    if end!=offset+2*p*ROW:return false
    var path_z=folder.get_base_dir().path_join("start/paths.axz")
    if not FileAccess.file_exists(path_z):
        path_z=folder.path_join("paths.axz")
    initial.clear()
    if FileAccess.file_exists(path_z):
        var w=FileAccess.open(path_z,FileAccess.READ)
        if not w or w.get_length()!=44+p*ROW:return false
        var z=w.get_buffer(w.get_length())
        if z.slice(0,8).get_string_from_ascii()!="AXVQ0001" or z.slice(8,40)!=b.slice(8,40) or z.decode_u32(z.size()-4)!=crc.crc32(z,z.size()-4):
            return false
        initial=array(z,40,p*96)
        if initial.is_empty():return false
    final=array(b,offset,p*96)
    if final.is_empty():return false
    var table=FileAccess.open(folder.path_join("motion.csv"),FileAccess.READ)
    if not table or table.get_csv_line().size()!=22:return false
    frames.clear()
    for i in total:
        var j=84+2*i*ROW
        var r=array(b,j,96)
        var v=array(b,j+ROW,96)
        if r.size()!=96 or v.size()!=96:return false
        for k in 96:
            v[k]*=100000.
        var row=table.get_csv_line()
        if row.size()!=22 or int(row[0])!=i*STEP:return false
        for item in row:
            if not item.is_valid_float() or not is_finite(float(item)):
                return false
        var c=Vector3(float(row[16]),float(row[17]),float(row[18]))
        work=float(row[5])
        var f={"at":i*STEP,"r":r,"v":v,"radius":float(row[7]),"spread":float(row[8]),
            "largest":int(row[10]),"edges":int(row[11]),"whole":float(row[13]),"mean":float(row[12]),
            "center":c,"potential":float(row[3])/(96*KB),"ext":float(row[4]),
            "residual":float(row[6]),"gap":float(row[15])}
        frames.append(f)
    for i in [0,last()]:
        var pts=initial if i==0 else final
        if pts.size()>0:
            for j in 96:
                var pos=Vector3.ZERO
                for k in p:pos+=pts[k*96+j]/float(p)
                if frames[i].r[j].distance_to(pos)>.0005*maxf(1.,pos.length()):
                    return false
    error=""
    return true

func last()->int:
    return frames.size()-1

func cloud()->PackedVector3Array:
    if at==0:return initial
    if at==last():return final
    return PackedVector3Array()

func seek(i:int):
    at=clampi(i,0,last())
    playing=false
    fraction=0.

func toggle_play():
    if at==last():at=0
    playing=not playing
    fraction=0.

func advance_clock(dt:float,rate:int)->bool:
    if not playing:return false
    fraction+=dt*rate/STEP
    if fraction<1.:return false
    at=mini(last(),at+int(fraction))
    fraction-=floor(fraction)
    if at>=last():playing=false
    return true
