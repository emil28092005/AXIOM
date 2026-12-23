extends "res://cell.gd"

const AREA=Vector2(916,490)
const GOLD=Color(1.,.345,.037)
const RIM=Color(.04,.44,.84)
var radius_A:=35.
var factor:=1.
var neighbors=[]
var smallest:=INF
var actual:=PackedVector3Array()
var offset=Vector3.ZERO
var washed=false
var width:=.4
var shell=MultiMeshInstance3D.new()

func create(quality:int):
    build(Color("5ee3d6"),quality)
    size=Vector2i(AREA)*quality
    # The projected column density of a normalized Gaussian, on a quad
    # covering +/- 4 standard deviations. This is a display mode only.
    var quad=QuadMesh.new()
    quad.size=Vector2(1.,1.)
    var mat=ShaderMaterial.new()
    mat.shader=Shader.new()
    mat.shader.code="""
shader_type spatial;
render_mode unshaded, cull_disabled, blend_add, depth_draw_never, shadows_disabled;
uniform float span=3.2;
void vertex() {
    MODELVIEW_MATRIX=VIEW_MATRIX*mat4(INV_VIEW_MATRIX[0], INV_VIEW_MATRIX[1], INV_VIEW_MATRIX[2],MODEL_MATRIX[3]);
    VERTEX.xy*=span;
}
void fragment() {
    vec2 p=(UV-vec2(.5))*8.;
    ALBEDO=COLOR.rgb;
    ALPHA=.87*exp(-.5*dot(p,p));
}
"""
    quad.material=mat
    shell.multimesh=buffer(quad,N)
    shell.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
    shell.visible=false
    add_child(shell)

func paint(frame:Dictionary,chosen:int,mode:int,look:float,tilt:float,scale:float,follow:bool,wide:bool,paths:PackedVector3Array):
    var r=frame.r
    marker=chosen
    actual=r
    neighbors.clear()
    smallest=INF
    var far:=0.
    # Camera translation affects the drawing only. Centre on the remaining
    # molecules after the selected one has escaped, unless tracking it.
    var rest=(frame.center*N-r[chosen])/(N-1)
    for i in N:
        if i!=chosen:
            var delta=r[i].distance_to(r[chosen])
            smallest=minf(smallest,delta)
            if delta<=5.5:
                neighbors.append(i)
    offset=r[chosen] if follow else (rest if smallest>10. and r[chosen].distance_to(frame.center)>25. else frame.center)
    for v in r:
        far=maxf(far,v.distance_to(offset))
    var size_A=maxf(33.,2.15*far+4.) if wide else 33.
    radius_A=size_A/scale
    factor=33./radius_A
    washed=mode==1
    var quantum=not paths.is_empty()
    shell.visible=washed and not quantum
    dust.visible=washed and quantum
    body.visible=not washed or quantum
    centers.resize(N)
    var mm=body.multimesh
    picking_radius=maxf(.19,(.24 if washed else 1.24)*factor)
    var highlight=Color(1.,.87,.47)
    if shell.visible:
        shell.multimesh.mesh.material.set_shader_parameter("span",8.*width*factor)
    for i in N:
        var p=world(r[i]-offset)*factor
        centers[i]=p
        var near=neighbors.has(i)
        var shade=Color(.017,.64,.59)
        if mode==2:
            shade=Color(.013,.109,.22) if not near else Color(.09,.64,1.)
        if i==chosen:
            shade=GOLD if not washed else highlight
        if shell.visible:
            shell.multimesh.set_instance_transform(i,Transform3D(Basis.IDENTITY,p))
            shell.multimesh.set_instance_color(i,shade)
        var rad=picking_radius*(1.12 if i==chosen else (.63 if mode==2 and not near else 1.))
        mm.set_instance_transform(i,Transform3D(Basis.IDENTITY.scaled(Vector3.ONE*rad),p))
        mm.set_instance_color(i,shade)
    if dust.visible:
        var pts=dust.multimesh
        if pts.instance_count!=paths.size():
            pts.instance_count=paths.size()
        pts.mesh.material.set_shader_parameter("gain",.27)
        pts.mesh.size=Vector2.ONE*.44*factor
        for k in paths.size():
            var p=world(paths[k]-offset)*factor
            pts.set_instance_transform(k,Transform3D(Basis.IDENTITY,p))
            pts.set_instance_color(k,highlight if k%N==chosen else Color(.035,.69,.66))
    camera.position=Vector3(sin(look)*cos(tilt),sin(tilt),cos(look)*cos(tilt))*62.
    camera.size=33.
    camera.look_at(Vector3.ZERO,Vector3.UP)
    render_target_update_mode=SubViewport.UPDATE_ONCE

func screen(v:Vector3)->Vector2:
    return camera.unproject_position(v)*(AREA.x/size.x)

func at_point(p:Vector2)->int:
    var best=-1
    var depth=INF
    var rad=maxf(9.,picking_radius*AREA.y/33.)
    for i in N:
        var v=centers[i]
        var d=screen(v).distance_to(p)
        if d<=rad and not camera.is_position_behind(v):
            var z=-camera.to_local(v).z-sqrt(maxf(0.,rad*rad-d*d))*33./AREA.y
            if z<depth:
                depth=z
                best=i
    return best

func point(r:Vector3)->Vector2:
    return screen(world(r-offset)*factor)

func rotation_for(v:Vector3)->Vector2:
    var d=world(v.normalized())
    var angle=atan2(d.x,d.z)
    return Vector2(angle,asin(clampf(d.y,-.945,.945)))
