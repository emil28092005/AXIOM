extends "res://ink.gd"

const NUCLEI=Rect2(44,144,878,304)
const PLANE=Rect2(91,141,578,578)
const COLORS=[ICE,SEA,SUN]
var target:ColorRect
var program:ShaderMaterial
var image:ImageTexture
var kind=-1
var last=-1
var r=PackedFloat64Array()
var symbols=""
var integral=0.
var zoom=1.
var center=0.
var pixels=1.
var unit=1.
var data={}
var w={}
var modes=-1
var mlast=-1
var caption=""
var raw=""
var focus=-1
var overlay=false
var classic=PackedFloat64Array()
var width=28.
var origin=-.5
var index=0
var frame=0
var meter=1.
var clock=""
var dir=1

func create(base,check):
    setup()
    checking=check
    mouse_filter=Control.MOUSE_FILTER_IGNORE
    target=ColorRect.new()
    target.mouse_filter=Control.MOUSE_FILTER_IGNORE
    add_child(target)
    target.show_behind_parent=true
    program=ShaderMaterial.new()
    var shader=Shader.new()
    shader.code=FileAccess.get_file_as_string(base.path_join("fields.gdshader"))
    program.shader=shader
    target.material=program
    program.set_shader_parameter("values",ImageTexture.create_from_image(Image.create_empty(1,1,false,Image.FORMAT_L8)))

func field(image_data):
    if image!=null and image.get_width()==image_data.get_width():
        image.update(image_data)
    else:
        image=ImageTexture.create_from_image(image_data)
        program.set_shader_parameter("values",image)

func reset():
    kind=-1
    last=-1
    visible=false

func show_at(rect:Rect2,new_kind):
    visible=true
    target.position=rect.position
    target.size=rect.size
    program.set_shader_parameter("size",rect.size)
    program.set_shader_parameter("wave",new_kind==3)
    if kind!=new_kind:
        last=-1
        kind=new_kind

func show_atoms(source,q,i,style,contours,chosen,gain):
    show_at(NUCLEI,style)
    r=source.row(q,i)
    symbols=q.m.atoms
    dir=int(q.m.direction)
    focus=chosen
    var count=symbols.length()
    var lo=r[3]
    var hi=r[2+count]
    if focus!=-1:
        lo=r[3+focus]
        hi=r[4+focus]
    center=(lo+hi)*.5
    var span=maxf(5.5,(hi-lo)*1.24+2.7)
    pixels=NUCLEI.size.x/span
    unit=1.
    while unit*pixels<65.:unit*=2.
    var pos=Vector3.ZERO
    var separation=9999.
    for j in count:
        pos[j]=pixels*(r[3+j]-center)
        if j:separation=minf(separation,pos[j]-pos[j-1])
    program.set_shader_parameter("nuclei",pos)
    program.set_shader_parameter("count",count)
    program.set_shader_parameter("radius",clampf(.27*separation,3.,8.5 if kind else 20.))
    program.set_shader_parameter("rings",contours)
    program.set_shader_parameter("exposure",gain)
    if style!=0:
        if i!=last:
            data=source.section(i/5,dir,style==1)
            if data.is_empty():
                reset()
                return false
            field(data.image)
        integral=data.integral
        program.set_shader_parameter("start",(center-.5*span-data.lo)/(data.hi-data.lo))
        program.set_shader_parameter("span",span/(data.hi-data.lo))
        program.set_shader_parameter("half_height",NUCLEI.size.y/(pixels*9.))
    last=i
    program.set_shader_parameter("cloud",style!=0)
    queue_redraw()
    return true

func show_wave(source,q,i,range_id,gain,both,ref):
    show_at(PLANE,3)
    index=i
    w=q
    if i!=last:field(source.probability(w,i))
    last=i
    overlay=both
    classic=ref
    origin=w.origin
    width=[w.length,12.,5.][range_id]
    # The first bin spans one half-step to the left of the first grid site.
    var h=w.length/w.n
    var offset=.5*h/w.length
    var mag=width/w.length
    program.set_shader_parameter("crop",Vector4(offset,offset,mag,mag))
    program.set_shader_parameter("exposure",gain)
    queue_redraw()

func _draw():
    if kind<0:return
    if kind==3:
        plane()
    else:
        nuclei()

func nuclei():
    var mid=NUCLEI.get_center()
    var at=Vector2(70,421)
    draw_line(at,at+Vector2(unit*pixels,0),WHITE,2.)
    for k in [0.,unit*pixels]:
        draw_line(at+Vector2(k,-5),at+Vector2(k,5),WHITE,2.)
    label(70,409,fmt(unit,0)+" Å",14,WHITE,true)
    var row=[]
    var count=symbols.length()
    var desired=[]
    for j in count:
        var x=mid.x+pixels*(r[3+j]-center)
        if x<NUCLEI.position.x+1 or x>NUCLEI.end.x-1:
            var right=x>mid.x
            var side=NUCLEI.end.x-19 if right else NUCLEI.position.x+19
            label(side,mid.y+6,("› " if right else "‹ ")+str(j+1),16,COLORS[j],true,.5)
            continue
        row.append(j)
        desired.append(x)
    for k in desired.size():
        desired[k]=clampf(desired[k],NUCLEI.position.x+37.,NUCLEI.end.x-37.)
        if k>0 and desired[k]-desired[k-1]<78.:
            var d=78.-(desired[k]-desired[k-1])
            desired[k]=minf(NUCLEI.end.x-37.,desired[k]+d*.5)
            for p in range(k-1,-1,-1):desired[p]=minf(desired[p],desired[p+1]-78.)
    for k in row.size():
        var j=row[k]
        var x=mid.x+pixels*(r[3+j]-center)
        var u=desired[k]
        var col=COLORS[j]
        var top=190.
        var end=mid.y-15 if kind!=0 else mid.y-23
        var tip=Vector2(x,end)
        draw_line(Vector2(u,top+14),tip,Color(BASE,.67),3.7,true)
        draw_line(Vector2(u,top+14),tip,Color(col,.78),1.2,true)
        box(Rect2(u-29,top-17,58,31),Color(BASE,.94),14,Color(col,.65))
        label(u,top+5,symbols[j]+" "+str(j+1),16,col,true,.5)
    if kind!=0:
        var tag=("∫ ρ  " if kind==2 else "∫ Σ  ")+fmt(integral,5)+" e⁻"
        box(Rect2(703,392,198,38),Color(BASE,.84),9)
        label(888,417,tag,16,SEA,true,1.)
    else:
        label(896,420,"Размер маркеров условный",14,PALE,false,1.)

func place(x,y):
    return PLANE.position+PLANE.size*Vector2((x-origin)/width,1.-(y-origin)/width)

func plane():
    var step=5. if width>14 else 2. if width>6 else 1.
    for j in range(13):
        var x=j*step
        if x>width+origin-.2:break
        var a=place(x,x)
        draw_line(Vector2(a.x,PLANE.position.y),Vector2(a.x,PLANE.end.y),Color(PALE,.16),1.)
        draw_line(Vector2(PLANE.position.x,a.y),Vector2(PLANE.end.x,a.y),Color(PALE,.16),1.)
        label(a.x,743,fmt(x,0),14,PALE,false,.5)
        label(75,a.y+5,fmt(x,0),14,PALE,false,1.)
    if width>10.:
        for i in 2:
            var a=place(0.,10.) if i==0 else place(10.,0.)
            var b=place(6.5,6.75) if i==0 else place(6.75,6.5)
            var c=place(6.5,width+origin) if i==0 else place(width+origin,6.5)
            var color=ICE if i==0 else SUN
            draw_dashed_line(a,b,Color(color,.7),1.5,5.)
            draw_dashed_line(b,c,Color(color,.7),1.5,5.)
    if overlay and classic.size()==20:
        var x=classic[4]-classic[3]
        var y=classic[5]-classic[4]
        var m=place(x,y)
        if PLANE.grow(-8.).has_point(m):
            draw_arc(m,7.,0,TAU,32,BASE,4.,true)
            draw_arc(m,7.,0,TAU,32,WHITE,2.,true)
            draw_circle(m,2.,WHITE)
    draw_rect(PLANE,BORDER,false,1.)
