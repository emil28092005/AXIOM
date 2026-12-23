extends SubViewport

const N=96
const VIEW=Vector2(674,390)
var camera=Camera3D.new()
var body=MultiMeshInstance3D.new()
var dust=MultiMeshInstance3D.new()
var light_color:=Color("50e2cd")
var centers=PackedVector3Array()
var L:=Vector3.ZERO
var focus:=Vector3.ZERO
var marker:=-1
var displayed_origin:=Vector3.ZERO
var picking_radius:=1.
var last_frame:=[]
var last_view:=[]

func light(direction:Vector3,tint:Color,power:float,casts:bool):
    var beam=DirectionalLight3D.new()
    beam.position=direction
    beam.light_color=tint
    beam.light_energy=power
    beam.shadow_enabled=casts
    beam.directional_shadow_max_distance=120.
    beam.shadow_normal_bias=.58
    beam.shadow_bias=.035
    add_child(beam)
    beam.look_at(Vector3.ZERO,Vector3.UP)

func build(tint:Color,quality:int=2):
    light_color=Color(.012,.65,.53) if tint.g>tint.r else Color(1.,.34,.016)
    size=Vector2i(VIEW)*quality
    transparent_bg=true
    own_world_3d=true
    render_target_update_mode=SubViewport.UPDATE_ONCE
    msaa_3d=Viewport.MSAA_4X
    var ambient=WorldEnvironment.new()
    var env=Environment.new()
    env.background_mode=Environment.BG_COLOR
    env.background_color=Color("0d192a")
    env.ambient_light_source=Environment.AMBIENT_SOURCE_COLOR
    env.ambient_light_color=Color("b3d6fa")
    env.ambient_light_energy=.32
    env.reflected_light_source=Environment.REFLECTION_SOURCE_SKY
    env.sky=Sky.new()
    var sky=ProceduralSkyMaterial.new()
    sky.sky_top_color=Color("a7c7d8")
    sky.sky_horizon_color=Color("697e8b")
    sky.ground_horizon_color=Color("456987")
    sky.ground_bottom_color=Color("121f39")
    env.sky.sky_material=sky
    env.tonemap_mode=Environment.TONE_MAPPER_ACES
    env.tonemap_exposure=.81
    env.tonemap_white=4.
    ambient.environment=env
    add_child(ambient)
    add_child(camera)
    camera.projection=Camera3D.PROJECTION_ORTHOGONAL
    camera.near=.1
    camera.far=180.
    camera.current=true
    light(Vector3(-3.2,5.,2.8),Color("fff7ec"),1.45,true)
    light(Vector3(2.,2.,-3.),Color("74caff"),1.75,false)
    light(Vector3(5.,-1.,2.),Color("9ebaff"),.46,false)
    var sphere=SphereMesh.new()
    sphere.radius=1.
    sphere.height=2.
    sphere.radial_segments=40
    sphere.rings=21
    var material=StandardMaterial3D.new()
    material.vertex_color_use_as_albedo=true
    material.roughness=.255
    material.metallic=.16
    sphere.material=material
    body.multimesh=buffer(sphere,N)
    add_child(body)
    var dot=QuadMesh.new()
    dot.size=Vector2(.44,.44)
    var m=ShaderMaterial.new()
    m.shader=Shader.new()
    m.shader.code="""
shader_type spatial;
render_mode unshaded, cull_disabled, blend_add, depth_draw_never, shadows_disabled;
uniform float gain=0.5;
void vertex() {
    MODELVIEW_MATRIX=VIEW_MATRIX*mat4(INV_VIEW_MATRIX[0], INV_VIEW_MATRIX[1], INV_VIEW_MATRIX[2],MODEL_MATRIX[3]);
}
void fragment() {
    float r=length(UV*2.-1.);
    float a=1.-smoothstep(.05,1.,r);
    ALBEDO=COLOR.rgb;
    ALPHA=gain*a;
}
"""
    dot.material=m
    dust.multimesh=buffer(dot,0)
    dust.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
    dust.visible=false
    add_child(dust)

func buffer(mesh:Mesh,n:int)->MultiMesh:
    var mm=MultiMesh.new()
    mm.transform_format=MultiMesh.TRANSFORM_3D
    mm.use_colors=true
    mm.mesh=mesh
    mm.instance_count=n
    return mm

func world(raw:Vector3)->Vector3:
    return Vector3(raw.x,raw.z,-raw.y)

func update(rec,frame:int,mode:int,bead:int,chosen:int):
    var state=[rec,frame,mode,bead,chosen]
    if state==last_frame:
        return
    last_frame=state
    last_view.clear()
    marker=chosen
    L=world(rec.box).abs()
    var cloud=mode==2 and rec.final and frame==rec.trace.size()-1
    var s=bead if mode==1 else 0
    var highlight=Color("fff5d5")
    centers.resize(N)
    picking_radius=.35 if cloud else 1.04
    for i in N:
        var p=world(rec.celled(rec.position(frame,i,s)))
        centers[i]=p
        var radius=picking_radius*(1.09 if i==chosen else 1.)
        body.multimesh.set_instance_transform(i,Transform3D(Basis.IDENTITY.scaled(Vector3.ONE*radius),p))
        body.multimesh.set_instance_color(i,highlight if i==chosen else light_color)
    dust.visible=cloud
    if cloud:
        var mm=dust.multimesh
        if mm.instance_count!=rec.beads*N:
            mm.instance_count=rec.beads*N
        mm.mesh.material.set_shader_parameter("gain",clampf(.235*sqrt(128./rec.beads),.115,.55))
        # One small sprite per real bead. No Gaussian positions are invented.
        for j in rec.beads:
            for i in N:
                var p=world(rec.celled(rec.position(frame,i,j+1)))
                mm.set_instance_transform(j*N+i,Transform3D(Basis.IDENTITY,p))
                mm.set_instance_color(j*N+i,highlight if i==chosen else light_color)
    render_target_update_mode=SubViewport.UPDATE_ONCE

func response(frame:Dictionary,arm:int,period:Vector3,chosen:int,mapping:bool,offset:Vector3):
    var state=["motion",frame.get("at"),frame.get("count"),frame.r[arm],frame.delta,chosen,mapping,offset]
    if state==last_frame:
        return
    last_frame=state
    last_view.clear()
    marker=chosen
    L=world(period).abs()
    displayed_origin=offset
    centers.resize(N)
    picking_radius=.98
    dust.visible=false
    var u=Vector3.ONE
    for i in N:
        var p=world(fold(frame.r[arm][i]-offset,period))
        centers[i]=p
        var strength=clampf(sqrt(frame.delta[i]/.55),0.,1.)
        var color=light_color
        if arm==1 and mapping:
            color=Color(.038,.148,.41).lerp(Color(.055,.54,.79),minf(strength*1.9,1.))
            color=color.lerp(Color(1.,.275,.016),clampf(2.*strength-1.,0.,1.))
        if i==chosen:
            color=Color(1.,.88,.59)
        var radius=1.12 if i==chosen else picking_radius
        body.multimesh.set_instance_transform(i,Transform3D(Basis.IDENTITY.scaled(u*radius),p))
        body.multimesh.set_instance_color(i,color)
    render_target_update_mode=SubViewport.UPDATE_ONCE

func fold(raw:Vector3,box:Vector3)->Vector3:
    var v=raw
    for k in 3:
        v[k]=wrapf(raw[k],-.5*box[k],.5*box[k])
    return v

func orient(yaw:float,pitch:float,zoom:float,track:bool):
    var target=[yaw,pitch,zoom,track]
    if target==last_view:
        return
    last_view=target
    focus=centers[marker] if track and marker>=0 else Vector3.ZERO
    camera.position=focus+Vector3(sin(yaw)*cos(pitch),sin(pitch),cos(yaw)*cos(pitch))*60.
    camera.size=26./zoom
    camera.look_at(focus,Vector3.UP)
    render_target_update_mode=SubViewport.UPDATE_ONCE

func project(p:Vector3)->Vector2:
    return camera.unproject_position(p)*(VIEW.x/size.x)

func edges()->PackedVector2Array:
    var dots=PackedVector2Array()
    for i in 8:
        var v=Vector3(L.x*(.5 if i&1 else -.5),L.y*(.5 if i&2 else -.5),L.z*(.5 if i&4 else -.5))
        dots.append(project(v))
    return dots

func pick(at:Vector2)->int:
    var best=-1
    var z=INF
    var radius=maxf(8.,picking_radius*VIEW.y/camera.size)
    for i in centers.size():
        var p=centers[i]
        var d=at.distance_to(project(p))
        if d<=radius:
            var front=-camera.to_local(p).z-sqrt(maxf(0.,radius*radius-d*d))*camera.size/VIEW.y
            if front<z:
                best=i
                z=front
    return best
