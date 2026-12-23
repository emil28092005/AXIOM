extends RefCounted

# A pair consists of the same captured particles compressed in the same way.
# Read the actual double-precision path files. A slice is NOT physical time.
const ROOT="res://series/"
const HEAD=120
const N=96
const P=256
const KINDS=["other","hcp","fcc"]
var entries: Array = []
var pair:=0
var branch:=1
var plane:=1
var paths:=PackedByteArray()
var classes:=PackedByteArray()
var colors=[]
var choices: Dictionary={}
var shifted:=false
var result:Dictionary={}

func initialize() -> bool:
    if not FileAccess.file_exists(ROOT+"index.json"):
        return false
    var data=JSON.parse_string(FileAccess.get_file_as_string(ROOT+"index.json"))
    if not data is Dictionary or data.get("version")!=1 or not data.get("states") is Array:
        return false
    if data.states.size()!=26:
        return false
    for i in data.states.size():
        var row=data.states[i]
        var seed=20261223 if i<2 else 5000+floori(i/2.)
        var field=24*(i%2)
        if not row is Dictionary or row.get("name")!="%d-%d"%[seed,field] or row.get("seed")!=seed or row.get("field")!=field:
            return false
    entries=data.states
    if FileAccess.file_exists(ROOT+"5011-after.json"):
        var record=JSON.parse_string(FileAccess.get_file_as_string(ROOT+"5011-after.json"))
        if record is Dictionary and record.get("name")=="5011-after" and record.get("seed")==5011 and record.get("field")==24:
            result=record
    for rgb in [Color(.15,.29,.59),Color(.027,.68,.55),Color(1.,.42,.062)]:
        var mat=StandardMaterial3D.new()
        mat.albedo_color=rgb.linear_to_srgb()
        mat.metallic=.16
        mat.roughness=.30
        colors.append(mat)
    if FileAccess.file_exists(ROOT+"hints.json"):
        var recipes=JSON.parse_string(FileAccess.get_file_as_string(ROOT+"hints.json"))
        if recipes is Dictionary:
            choices=recipes
    return true

# This is a separate, recorded branch. It never replaces a player's world.
func reference_ready() -> bool:
    return not result.is_empty()

func reference_pair() -> bool:
    return reference_ready() and pair==11 and branch==1

func show_movie(ui) -> bool:
    var path=ROOT+"5011-drive.glb"
    if not reference_ready() or FileAccess.get_sha256(path)!=result.drive_sha256:
        ui.announce("Не удалось проверить запись сдвигов")
        return false
    if not ui.load_file(path):
        return false
    ui.in_movie=true
    ui.file_title="Запись 5011   ·   Два сдвига"
    return true

func show_result(ui,post:bool) -> bool:
    var index=6 if ui.current==6 and reference_pair() else 5
    return read(ui,index,11,1,post)

func reference_controls(ui):
    if ui.in_movie:
        ui.button(Rect2(34,200,182,38),"Итог при 4,2 K   C","reference",false,false,15)
        return
    if ui.show_pair() and reference_pair():
        var toggle="Без сдвигов   C" if shifted else "Два сдвига   C"
        ui.button(Rect2(34,200,182,38),toggle,"reference",false,false,15)
        ui.button(Rect2(34,247,182,38),"Повтор   ·   4,8 пс","replay5011",false,false,15)

func original():
    return entries[2*pair+branch]

func current():
    return result if shifted else original()

func sample_title():
    return "Пример" if pair==0 else "Пара "+str(5000+pair)

func caption():
    if shifted:
        return "Запись 5011   ·   Два сдвига"
    if reference_pair():
        return "Пара 5011   ·   Без сдвигов"
    return sample_title()+"   ·   "+("Поле 24 K в начале" if branch else "Без поля")

func start_path(row) -> String:
    var world="5011-24" if row.name=="5011-after" else row.name
    return ProjectSettings.globalize_path("res://native/starts/"+world).simplify_path()

func read(ui,index:int,new_pair:int,new_branch:int,after:=false) -> bool:
    if after and (new_pair!=11 or new_branch!=1 or not reference_ready()):
        return false
    var item=result if after else entries[2*new_pair+new_branch]
    var prefix=ROOT+item.name
    if FileAccess.get_sha256(prefix+".glb")!=item.glb_sha256:
        ui.announce("Не удалось проверить снимок 3D")
        return false
    var raw=PackedByteArray()
    var tags=PackedByteArray()
    if index==6:
        if FileAccess.get_sha256(prefix+".axp")!=item.axp_sha256 or FileAccess.get_sha256(prefix+".cna")!=item.cna_sha256:
            ui.announce("Повреждён файл срезов")
            return false
        raw=FileAccess.get_file_as_bytes(prefix+".axp")
        tags=FileAccess.get_file_as_bytes(prefix+".cna")
        if (raw.size()!=HEAD+N*P*24+4 or tags.size()!=N*P or raw.slice(0,8).get_string_from_ascii()!="AXPH0001"
            or raw.decode_u32(8)!=7 or raw.decode_u32(12)!=P or raw.decode_double(48)!=4.2 or raw.decode_u64(56)!=1400):
            ui.announce("Нужны завершённые пути при 4,2 K")
            return false
    if not ui.load_file(prefix+".glb",index):
        return false
    pair=new_pair
    branch=new_branch
    shifted=after
    paths=raw
    classes=tags
    if index==6:
        set_plane(ui.stage,plane)
    return true

func set_plane(view,k:int):
    plane=clampi(k,1,P)
    var box=view.meta.box_A
    var h=0
    var f=0
    for i in N:
        var j=(plane-1)*N+i
        var offset=HEAD+24*j
        var pos=Vector3.ZERO
        for axis in 3:
            var x=paths.decode_double(offset+8*axis)
            pos[axis]=x-box[axis]*round(x/box[axis])
        view.pieces[i].position=Vector3(pos.x,pos.z,-pos.y)*view.scale_A
        var tag=classes[j]
        view.pieces[i].material_override=colors[tag]
        view.tags[i].environment=KINDS[tag]
        h+=int(tag==1)
        f+=int(tag==2)
    view.meta.slice=plane
    view.meta.representation="slice"
    view.update_camera()
    return Vector2i(h,f)

func controls(ui):
    var row=current()
    var slice_mode=ui.current==6
    ui.button(Rect2(31,731,121,42),"Стоп" if ui.stage.auto_rotate else "Вращение","play",false,false,15)
    ui.button(Rect2(162,731,89,42),"Грани","box",ui.stage.show_box,false,15)
    ui.button(Rect2(277,731,40,42),"‹","pair_prev",false,false,22)
    ui.t(319,758,sample_title(),15,ui.WHITE,true,122,HORIZONTAL_ALIGNMENT_CENTER)
    ui.button(Rect2(442,731,40,42),"›","pair_next",false,false,22)
    if slice_mode:
        ui.button(Rect2(508,731,40,42),"−","slice_prev",false,false,20)
        ui.t(548,758,"%d / 256"%plane,15,ui.WHITE,true,100,HORIZONTAL_ALIGNMENT_CENTER)
        ui.button(Rect2(649,731,40,42),"+","slice_next",false,false,20)
    else:
        ui.button(Rect2(508,731,181,42),"Срез %d из 256"%plane,"tab6",false,false,15)
    if ui.available and row.layers9!="------" and FileAccess.file_exists(start_path(row).path_join("quench.axp")):
        ui.button(Rect2(713,731,195,42),"Сдвиг при 9 K","pair_live",false,true,16)
    elif ui.available:
        ui.right(908,758,"Нет слоёв при 9 K",15,ui.SOFT,true,199)
    else:
        ui.button(Rect2(713,731,195,42),"Сравнить с парой","switch_field",false,true,15)
    if slice_mode:
        ui.t(32,805,"← →   срез     Home / End   первый и последний     X   сменить поле",14,ui.SOFT)
    else:
        ui.t(32,805,"Page Up / Down   сменить пару     X   сменить поле     7   срезы",14,ui.SOFT)
    var suffix="Старт при 9 K   "+(row.layers9 if row.layers9!="------" else "не определены")
    ui.right(908,805,suffix,14,ui.SOFT,true,260)
