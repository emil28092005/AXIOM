extends SubViewport

# A renderer of exported measurements. There is deliberately no thermostat,
# re-integration or inferred molecular bond in the player.
var camera := Camera3D.new()
var room := Node3D.new()
var model: Node3D
var player: AnimationPlayer
var pieces: Array = []
var tags: Array = []
var pulse_layer:=-1
var pulse_materials:Array=[]
var meta := {}
var duration := 0.
var at := 0.
var playing := false
var speed := 1.
var pitch := .22
var yaw := -.39
var zoom := 1.
var auto_rotate := false
var show_box := true
var wrapped := true
var selected := -1
var tracked := false
var size_base := 2.85
var atom := false
var focus := Vector3.ZERO
var scale_A := .1
var isolate := false
var resolution := Vector2(940,644)
var directions := [Vector3.RIGHT, Vector3.FORWARD, Vector3.UP]

func initialize():
    size = Vector2i(resolution)
    transparent_bg = true
    own_world_3d = true
    render_target_update_mode = SubViewport.UPDATE_ALWAYS
    msaa_3d = Viewport.MSAA_4X
    var ambient := WorldEnvironment.new()
    var env := Environment.new()
    env.background_mode = Environment.BG_COLOR
    env.background_color = Color("0d192a")
    env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
    env.ambient_light_color = Color("b3d6fa")
    env.ambient_light_energy = .30
    env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
    env.sky = Sky.new()
    var sky := ProceduralSkyMaterial.new()
    sky.sky_top_color=Color("a7c7d8")
    sky.sky_horizon_color=Color("697e8b")
    sky.ground_horizon_color=Color("456987")
    sky.ground_bottom_color=Color("121f39")
    env.sky.sky_material = sky
    env.tonemap_mode = Environment.TONE_MAPPER_ACES
    env.tonemap_exposure = .81
    env.tonemap_white = 4.
    ambient.environment=env
    add_child(ambient)
    add_child(room)
    add_child(camera)
    camera.projection=Camera3D.PROJECTION_ORTHOGONAL
    camera.near=.01
    camera.far=240.
    camera.current=true
    light(Vector3(-3.2,5.,2.8), Color("fff7ec"), 1.45, true)
    light(Vector3(2.,2.,-3.), Color("74caff"), 1.9, false)
    light(Vector3(5.,-1.,2.), Color("9ebaff"), .51, false)

func light(v:Vector3, tint:Color, energy:float, casts:bool):
    var beam:=DirectionalLight3D.new()
    beam.position=v
    beam.light_color=tint
    beam.light_energy=energy
    beam.shadow_enabled=casts
    beam.directional_shadow_max_distance=24.
    beam.shadow_normal_bias=.82
    beam.shadow_bias=.032
    beam.light_angular_distance=0.
    add_child(beam)
    beam.look_at(Vector3.ZERO,Vector3.UP)

# Only read a single embedded binary buffer. The viewer expects AXIOM's GLB
# layout and never follows external scene resources.
func open_glb(path:String) -> bool:
    var stream:=FileAccess.open(path,FileAccess.READ)
    if stream==null or stream.get_length()<32 or stream.get_length()>64000000:
        return false
    var bytes:=stream.get_buffer(stream.get_length())
    if bytes.decode_u32(0)!=0x46546c67 or bytes.decode_u32(4)!=2 or bytes.decode_u32(8)!=bytes.size():
        return false
    var end:=20+bytes.decode_u32(12)
    if end+8>bytes.size() or end>4000000 or bytes.decode_u32(16)!=0x4e4f534a:
        return false
    var content=JSON.parse_string(bytes.slice(20,end).get_string_from_utf8())
    if not content is Dictionary or not content.get('asset') is Dictionary:
        return false
    if content.asset.get('generator')!="AXIOM / glb96" or content.has('images') or content.has('extensions'):
        return false
    if not content.get('buffers') is Array or content.buffers.size()!=1 or not content.buffers[0] is Dictionary or content.buffers[0].has('uri'):
        return false
    if not content.get('nodes') is Array or not content.nodes.size() in [9,97]:
        return false
    if not content.nodes[0] is Dictionary or not content.nodes[0].get('extras') is Dictionary:
        return false
    var data=content.nodes[0].extras.get("axiom")
    if not valid_data(data,content.nodes.size()-1):
        return false
    var doc:=GLTFDocument.new()
    var state:=GLTFState.new()
    if doc.append_from_buffer(bytes,"",state)!=OK:
        return false
    var fps=30.
    if data.mode=="vacuum":fps=clampf(data.fs_per_second*(data.frames-1.)/data.duration_fs,.05,1000.)
    var instance=doc.generate_scene(state,fps,false,false)
    if instance==null:
        return false
    var group=instance.get_node_or_null("AXIOM")
    var animator=instance.find_child("*AnimationPlayer*",true,false)
    if not group or group.get_child_count()!=int(data.particles) or (data.mode!="state" and not animator):
        instance.free()
        return false
    var table=[]
    for piece in group.get_children():
        var extra=piece.get_meta("extras",{})
        var tag=extra.get("axiom") if extra is Dictionary else null
        if not piece is MeshInstance3D or not valid_tag(tag,data.mode):
            instance.free()
            return false
        # JSON numbers come back as floats. IDs from the dynamics library
        # are ints. Normalize before comparing the ancestry of a molecule.
        for key in ["cell","molecule","proton","electron"]:
            if tag.has(key):
                tag[key]=int(tag[key])
        for key in ["protons","electrons"]:
            if tag.has(key):
                tag[key]=tag[key].map(func(v): return int(v))
        table.append(tag)
    if (animator!=null)!=(data.mode!="state") or (animator and animator.get_animation_list().size()!=1):
        instance.free()
        return false
    var keep=meta.get("mode")=="state" and data.mode=="state" and same_origin(table)
    if model:
        model.free()
    model=instance
    room.add_child(instance)
    meta=data
    pieces=group.get_children()
    tags=table
    pulse_layer=-1
    pulse_materials.clear()
    if meta.mode=="pulse" and meta.impulses.size()>1:
        # External GLBs mark every layer driven in the whole recording.
        # In AXIOM only the layer for the current impulse is highlighted.
        for color in [Color(.085,.39,.52),Color(1.,.45,.053)]:
            var mat=StandardMaterial3D.new()
            mat.albedo_color=color.linear_to_srgb()
            mat.metallic=.16
            mat.roughness=.30
            pulse_materials.append(mat)
    atom=meta.mode=="atoms"
    scale_A=meta.metres_per_angstrom
    room.scale=Vector3.ONE*.1/scale_A
    player=animator
    if player:
        var name_key=player.get_animation_list()[0]
        duration=player.get_animation(name_key).length
        player.play(name_key)
        player.pause()
    else:
        duration=0.
    speed=1.
    wrapped=true
    playing=duration>0
    if keep:
        select(selected)
        return true
    selected=-1
    tracked=false
    isolate=false
    focus=Vector3.ZERO
    seek(0.)
    frame_view()
    return true

func numeric(v):
    return (v is float or v is int) and is_finite(v)

func lengths_ok(v):
    return v is Array and v.size()==3 and v.all(func(d): return numeric(d) and d>0.)

func valid_tag(tag,mode):
    if not tag is Dictionary or not numeric(tag.get("cell")) or not numeric(tag.get("molecule")):
        return false
    if mode=="atoms":
        return numeric(tag.get("proton")) and numeric(tag.get("electron"))
    if mode=="pulse" and (not numeric(tag.get("layer")) or int(tag.layer)!=tag.layer or tag.layer<1 or tag.layer>6):
        return false
    if not tag.get("seed") is String or not tag.get("protons") is Array or not tag.get("electrons") is Array:
        return false
    return (tag.protons.size()==2 and tag.electrons.size()==2 and
            tag.protons.all(numeric) and tag.electrons.all(numeric))

func valid_data(data,n):
    if not data is Dictionary or data.get("particles")!=n or not data.get("mode") in ["atoms","state","compression","pulse","response","vacuum"]:
        return false
    for key in ["metres_per_angstrom","markers_radius_A","frames"]:
        if not numeric(data.get(key)):
            return false
    if not (.001<=data.metres_per_angstrom and data.metres_per_angstrom<=10. and data.markers_radius_A>0.):
        return false
    if data.frames!=int(data.frames) or data.frames<1 or data.frames>12000 or data.get("periodic")!=(data.mode not in ["atoms","vacuum"]):
        return false
    if data.mode=="atoms":
        if n!=8 or not numeric(data.get("highlighted")) or not numeric(data.get("cell")):
            return false
    elif n!=96:
        return false
    if data.mode in ["state","pulse","response"] and not lengths_ok(data.get("box_A")):
        return false
    if data.mode=="state":
        return (data.frames==1 and data.get("stage") is String and numeric(data.get("temperature_K"))
                and numeric(data.get("slice")) and numeric(data.get("slices"))
                and data.get("sequence","------") is String and numeric(data.get("density_kg_m3",0)))
    if data.frames<2 or not numeric(data.get("duration_fs")) or not numeric(data.get("fs_per_second")):
        return false
    if data.duration_fs<=0 or data.fs_per_second<1 or data.fs_per_second>10000:
        return false
    var required=["temperature_by_frame_K"]
    match data.mode:
        "vacuum":
            if data.get("representation")=="free_path_centroids":
                if not numeric(data.get("slices")) or not float(data.slices) in [16.,32.,64.,128.,256.] or not numeric(data.get("temperature_K")) or not numeric(data.get("marker")):
                    return false
                required=["nearest_A","largest_group"]
            elif data.get("representation")=="free_packet_centres":
                if not numeric(data.get("sigma_A")) or not numeric(data.get("release_fs")):
                    return false
                required=["energy_per_molecule_K","largest_group"]
            else:return false
        "response":
            if not data.get("branch") in ["control","stimulated"] or not numeric(data.get("temperature_K")) or not numeric(data.get("slices")):
                return false
            required=["pair_work_eV","pair_max_A","pair_rms_A"]
        "atoms": required.append_array(["pairs_by_frame","bound_by_frame"])
        "compression": required.append("box_by_frame_A")
        "pulse":
            required.append_array(["work_by_frame_eV","order_by_frame"])
            if not data.get("impulses") is Array or data.impulses.is_empty():
                return false
            var previous=-1.
            for event in data.impulses:
                if not event is Dictionary or not numeric(event.get("layer")) or not numeric(event.get("start_fs")) or not numeric(event.get("angle_deg")):
                    return false
                if int(event.layer)!=event.layer or event.layer<1 or event.layer>6 or event.start_fs<=previous or event.start_fs>=data.duration_fs:
                    return false
                previous=event.start_fs
            if data.impulses[0].start_fs!=0:
                return false
    for key in required:
        if not data.get(key) is Array or data[key].size()!=int(data.frames):
            return false
        if key=="box_by_frame_A":
            if not data[key].all(lengths_ok):
                return false
        elif key=="order_by_frame":
            for pair in data[key]:
                if not pair is Array or pair.size()!=3 or not numeric(pair[0]) or not numeric(pair[1]) or not pair[2] is String:
                    return false
        elif not data[key].all(numeric):
            return false
    return true

# A molecule number alone is local to one run. Match the incoming particle
# labels and the source seed before retaining an inspection across states.
func same_origin(table):
    if table.size()!=tags.size():
        return false
    for i in tags.size():
        for key in ["seed","molecule","cell","protons","electrons"]:
            if tags[i].get(key)!=table[i].get(key):
                return false
    return true

func seek(t:float):
    at=clampf(t,0.,duration)
    if player:
        player.seek(at,true,true)
        fold_positions()
        if not pulse_materials.is_empty():
            var layer=int(pulse_at().layer)
            if pulse_layer!=layer:
                pulse_layer=layer
                for i in pieces.size():
                    pieces[i].material_override=pulse_materials[int(tags[i].layer==layer)]
    update_camera()

func pulse_at():
    var impulse=meta.impulses[0]
    var time_fs=roundi(sample_index()*meta.duration_fs/(meta.frames-1.))
    # The frame closing one move still describes its forces and energy.
    for event in meta.impulses:
        if event.start_fs>=time_fs:
            break
        impulse=event
    return impulse

func fold_positions():
    if not wrapped or not player or not meta.periodic:
        return
    var b=box()
    if b.size()!=3:
        return
    var lengths=Vector3(b[0],b[2],b[1])*scale_A
    for piece in pieces:
        var v=piece.position
        for k in 3:
            v[k]=wrapf(v[k],-.5*lengths[k],.5*lengths[k])
        piece.position=v

func update_motion(delta:float):
    if auto_rotate:
        yaw+=delta*.21
    if playing:
        seek(at+delta*speed)
        if at>=duration:
            playing=false
    else:
        update_camera()

func sample_index() -> int:
    return roundi((meta.frames-1)*at/duration) if player else 0

func frame_view():
    zoom=1.
    pitch=.225
    yaw=-.44
    tracked=false
    show_box=meta.mode not in ["atoms","vacuum"]
    auto_rotate=false
    size_base={"atoms":.89,"compression":4.05,"pulse":2.21,"response":2.63,"vacuum":3.35,"state":2.63,"live":2.48}[meta.mode]
    if meta.mode in ["state","response"]:
        size_base=maxf(1.95, .144*float(meta.box_A[2]))
    update_camera()

func update_camera():
    if not model:
        return
    var cp=cos(pitch)
    focus=pieces[selected].global_position if selected>=0 and tracked else Vector3.ZERO
    var back:=9.
    if meta.mode=="vacuum":
        var center=Vector3.ZERO
        for p in pieces:center+=p.global_position/96.
        if not tracked:focus=center
        var distance:=0.
        for p in pieces:distance=maxf(distance,focus.distance_to(p.global_position))
        size_base=maxf(2.4,2.1*(distance+.13))
        back=maxf(back,distance+.4)
        camera.far=maxf(240.,back+distance+2.)
    else:camera.far=240.
    camera.size=size_base/zoom
    camera.position=focus+Vector3(sin(yaw)*cp,sin(pitch),cos(yaw)*cp)*back
    camera.look_at(focus,Vector3.UP)
    camera.h_offset=-camera.size*.06 if meta.mode=="live" and not tracked else 0.

func orbit(motion:Vector2):
    auto_rotate=false
    yaw-=motion.x*.008
    pitch=clampf(pitch+motion.y*.008,-1.51,1.51)
    update_camera()

func magnify(ratio:float):
    zoom=clampf(zoom*ratio,.40,240. if meta.mode=="vacuum" else 6.)
    update_camera()

func projected(i:int) -> Vector2:
    return camera.unproject_position(pieces[i].global_position)

func px_per_A() -> float:
    return resolution.y*.1/camera.size

func identify(where:Vector2) -> int:
    var best=1.e6
    var ident=-1
    var radius=meta.markers_radius_A*px_per_A()
    for i in pieces.size():
        if not pieces[i].visible:
            continue
        var distance=projected(i).distance_to(where)
        if distance<=radius+1.5:
            var z=-camera.to_local(pieces[i].global_position).z
            if z<best:
                best=z
                ident=i
    return ident

func position_A(i:int) -> Vector3:
    var v=pieces[i].position/scale_A
    return Vector3(v.x,-v.z,v.y)

func box():
    if meta.has("box_by_frame_A"):
        var u=clampf(at/duration*(meta.frames-1),0.,meta.frames-1)
        var a=meta.box_by_frame_A[floori(u)]
        var b=meta.box_by_frame_A[ceili(u)]
        var out=[]
        for i in 3:
            out.append(lerpf(a[i],b[i],u-floor(u)))
        return out
    return meta.get("box_A",[])

func select(i:int):
    selected=i
    if i<0:
        tracked=false
        isolate=false
    for j in pieces.size():
        if not isolate:
            pieces[j].visible=true
        elif atom:
            pieces[j].visible=tags[j].molecule==tags[selected].molecule
        else:
            pieces[j].visible=tags[j].cell==tags[selected].cell
    update_camera()
