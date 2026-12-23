extends Control

const BASE=Color("071120")
const WHITE=Color("f1f7ff")
const PAPER=Color("0c1a2c")
const LIGHT=Color("15283d")
const BORDER=Color("233a54")
const DIM=Color("8ca8c4")
const PALE=Color("b8cce1")
const SEA=Color("59dfce")
const SUN=Color("ffb670")
const ICE=Color("92baff")
const ERROR=Color("ffa994")
const FULL=Vector2(1440,900)

var regular:Font
var bold:FontVariation
var buttons:Array=[]
var cursor=Vector2(-1,-1)
var hint:=""
var over:=""
var notice:=""
var remaining:=0.
var checking:=false
var overflows:={}

func setup():
    regular=ThemeDB.fallback_font
    bold=FontVariation.new()
    bold.base_font=regular
    bold.variation_embolden=.65

func fmt(value,n:int=2)->String:
    if value==null:
        return "—"
    if absf(value)<.5*pow(10.,-n):
        value=0.
    return (("%."+str(n)+"f")%value).replace(".",",").replace("-","−")

func deg(value)->String:
    return fmt(value,0 if is_equal_approx(value,roundf(value)) else 1)

func box(rect:Rect2,bg:Color,radius:int=10,rim:Color=Color.TRANSPARENT):
    if radius==0 and rim.a==0:
        draw_rect(rect,bg)
        return
    var style=StyleBoxFlat.new()
    style.bg_color=bg
    style.set_corner_radius_all(radius)
    if rim.a>0.:
        style.set_border_width_all(1)
        style.border_color=rim
    draw_style_box(style,rect)

func label(px,py,value,sz:int=16,col:Color=WHITE,heavy:=false,align:=0.,max_w:=0.):
    var font=bold if heavy else regular
    var text=str(value)
    var w=font.get_string_size(text,HORIZONTAL_ALIGNMENT_LEFT,-1,sz).x
    if max_w>0:
        while w>max_w and sz>11:
            sz-=1
            w=font.get_string_size(text,HORIZONTAL_ALIGNMENT_LEFT,-1,sz).x
        if w>max_w:
            while w>max_w and text.length()>2:
                text=text.left(text.length()-2)+"…"
                w=font.get_string_size(text,HORIZONTAL_ALIGNMENT_LEFT,-1,sz).x
    var x=px-w*align
    if checking and (x<0 or x+w>FULL.x or py<sz-2 or py>895) and not text in overflows:
        printerr("Outside viewport ",x," ",py,"  ",text)
        overflows[text]=true
    draw_string(font,Vector2(roundf(x),roundf(py)),text,HORIZONTAL_ALIGNMENT_LEFT,-1,sz,col)

func area(rect:Rect2,key:String,tip:String):
    buttons.append([rect,key,tip])
    if rect.has_point(cursor):
        hint=tip
        over=key

func button(rect:Rect2,value:String,key:String,tip:String="",on:=false,tint:Color=SEA,px:=15,primary:=false):
    var enabled=key!=""
    var mouse=rect.has_point(cursor) and enabled
    var bg=LIGHT if enabled else Color("0d192a")
    var rim=BORDER
    var fg=WHITE if enabled else DIM
    if on:
        bg=Color(tint,.13)
        rim=Color(tint,.6)
        fg=tint
    if mouse:
        bg=bg.lerp(tint,.13)
        rim=tint
    if primary and enabled:
        bg=tint.lerp(Color.WHITE,.16 if mouse else 0.)
        fg=BASE
        rim=bg
    box(rect,bg,8,rim)
    label(rect.get_center().x,rect.get_center().y+px*.35,value,px,fg,on or primary,.5,rect.size.x-12.)
    if enabled:
        area(rect,key,tip)

func begin_page():
    draw_rect(Rect2(Vector2.ZERO,FULL),BASE)
    hint=""
    over=""
    buttons.clear()

func brand():
    for k in [2,1,0]:
        var v=Vector2(43,26+k*6)
        draw_colored_polygon(PackedVector2Array([v+Vector2(-17,0),v+Vector2(0,-8),v+Vector2(17,0),v+Vector2(0,8)]),[SEA,SUN,ICE][k])
    label(74,41,"AXIOM",23,WHITE,true)
    label(177,41,"/",21,DIM)
    label(204,41,"Нагрев",22,PALE,true)

func notify(text:String,seconds:=3.5):
    notice=text
    remaining=seconds
    queue_redraw()

func foot(default_text:String):
    var text=hint if hint!="" else default_text
    if remaining>0. and notice!="":
        text=notice
    label(720,881,text,15,SEA if remaining>0. and notice!="" else PALE,false,.5,1386.)
    mouse_default_cursor_shape=Control.CURSOR_POINTING_HAND if over!="" else Control.CURSOR_ARROW

func hit(point:Vector2)->String:
    for i in range(buttons.size()-1,-1,-1):
        if buttons[i][0].has_point(point):
            return buttons[i][1]
    return ""
