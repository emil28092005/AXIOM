extends SceneTree

# Read the binary payload independently of Godot's interpolation, then compare
# with the decoded AnimationPlayer at each recorded simulation time.
func check_file(path):
    var doc=GLTFDocument.new()
    var state=GLTFState.new()
    if doc.append_from_file(path, state) != OK:
        return 2
    var meta0=state.json.nodes[0].extras.axiom
    var fps=30.
    if meta0.mode=="vacuum":fps=clampf(meta0.fs_per_second*(meta0.frames-1.)/meta0.duration_fs,.05,1000.)
    var nodes=doc.generate_scene(state, fps, false, false)
    root.add_child(nodes)
    var first=nodes.get_child(0)
    var meta=first.get_meta("extras",{}).axiom
    var raw=FileAccess.get_file_as_bytes(path)
    var head=JSON.parse_string(raw.slice(20,20+raw.decode_u32(12)).get_string_from_utf8())
    var start=28+raw.decode_u32(12)
    var objects=first.get_children()
    if objects.size()!=int(meta.particles):
        return 3
    var worst=0.
    for i in objects.size():
        var node=head.nodes[i+1]
        if objects[i].name!=node.name or not objects[i].get_meta("extras").recursive_equal(node.extras,10):
            return 4
        var v=node.translation
        var d=objects[i].position.distance_to(Vector3(v[0],v[1],v[2]))
        worst=maxf(worst,d)
    var player=nodes.find_child("*AnimationPlayer*",true,false)
    if meta.mode!="state":
        var names=player.get_animation_list()
        if names.size()!=1 or player.get_animation(names[0]).get_track_count()!=objects.size():
            return 5
        var tracks=head.animations[0].samplers
        var offset=start+int(head.bufferViews[head.accessors[tracks[0].input].bufferView].byteOffset)
        player.play(names[0])
        for f in int(meta.frames):
            var t=raw.decode_float(offset+4*f)
            player.seek(t,true,true)
            for i in objects.size():
                var j=start+int(head.bufferViews[head.accessors[tracks[i].output].bufferView].byteOffset)+12*f
                var v=Vector3(raw.decode_float(j),raw.decode_float(j+4),raw.decode_float(j+8))
                worst=maxf(worst,v.distance_to(objects[i].position))
    print(path.get_file(),"  ",int(meta.particles)," nodes × ",int(meta.frames)," poses. Max deviation ",worst/meta.metres_per_angstrom," A")
    nodes.free()
    return 0 if worst/meta.metres_per_angstrom<.0002 else 6

func _initialize():
    call_deferred("_test_all")

func _test_all():
    var args=OS.get_cmdline_user_args()
    if args.is_empty():
        quit(1)
        return
    for path in args:
        var err=check_file(path)
        if err:
            printerr("GLB import failed ",path,"   ",err)
            quit(err)
            return
    quit(0)
