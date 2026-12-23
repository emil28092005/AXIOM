extends RefCounted

const WHITE=Color("f1f6fc")
const INK=Color("07101b")
const BOARD=Color("0c1827")
const LINE=Color("243950")
const SOFT=Color("92abc8")
const TEAL=Color("5ce4cf")
const ORANGE=Color("ffb762")
const ANGLES=[150,90,30,210,-90,-30]
const ARROWS=["↖","↑","↗","↙","↓","↘"]

static func header(ui,live):
    var f=live.frame
    ui.t(970,111,"Сдвиг слоя",24,WHITE,true)
    ui.row(153,"Слой  /  угол","%d   /   %d°"%[live.layer,live.angle],ORANGE)
    ui.row(189,"Температура",ui.number(f.temperature_K,2)+" K")
    ui.row(225,"Работа силы",ui.number(f.work_eV,5)+" эВ")
    ui.row(261,"Слои","Не определены" if f.sequence=="------" else f.sequence)
    ui.order_bars(f.hcp,f.fcc)

static func option(ui,rect,label,cmd,selected,blocked=false,px=15):
    if not blocked:
        ui.button(rect,label,cmd,selected,false,px)
    else:
        ui.tile(rect,Color("193a42") if selected else Color("112131"),7)
        ui.t(rect.position.x,rect.get_center().y+px*.35,label,px,TEAL if selected else SOFT,selected,rect.size.x,HORIZONTAL_ALIGNMENT_CENTER)

static func panel(ui,live):
    var busy=live.active()
    ui.t(970,408,"Слой",15,WHITE,true)
    ui.right(1290,408,"16 молекул",14,SOFT)
    for i in 6:
        option(ui,Rect2(970+54*i,423,49,38),str(i+1),"layer:"+str(i+1),live.layer==i+1,busy)
    ui.t(970,497,"Направление в плоскости xy",15,WHITE,true)
    for i in 6:
        var angle=ANGLES[i]
        option(ui,Rect2(970+109*(i%3),512+44*floori(i/3.),102,38),ARROWS[i]+"  "+str(angle)+"°","angle:"+str(angle),live.angle==angle,busy)
    ui.t(970,628,"Жёсткость, эВ/Å²",15,WHITE,true)
    for i in 3:
        option(ui,Rect2(970+109*i,642,102,38),live.STRENGTHS[i],"strength:"+str(i+1),live.strength==i+1,busy)
    ui.button(Rect2(970,712,120,42),"Сохранить","save96",false,false,14)
    var text="В лабораторию" if ui.has_laboratory() else "Выгрузить опыт"
    option(ui,Rect2(1100,712,190,42),text,"branch96",true,busy or live.frame.length==1,14)
    ui.t(970,797,"S   сохранить     O   открыть     K   выгрузить",14,SOFT)

static func indicators(ui,live):
    var f=live.frame
    var value=f.hcp if live.goal==0 else f.fcc
    var goal="ГПУ" if live.goal==0 else "ГЦК"
    ui.t(35,207,"Цель   /   96 "+goal,16,SOFT,true)
    ui.button(Rect2(34,224,70,34),"ГПУ","goal:0",live.goal==0,false,14)
    ui.button(Rect2(112,224,70,34),"ГЦК","goal:1",live.goal==1,false,14)
    ui.t(35,294,"%d из 96"%value,19,TEAL if value==96 else WHITE,true)
    if live.reached():
        ui.t(35,324,"Цель достигнута",15,TEAL,true)
    elif live.active():
        ui.t(35,324,"Пауза" if live.paused else ("Действие силы" if f.elapsed_fs<1100 else "Релаксация"),15,SOFT,true)
    if ui.active_key not in ["base","external"]:
        ui.button(Rect2(34,355,142,36),"К образцу","back_sample",false,false,14)
    if ui.active_key!="base":
        ui.button(Rect2(34,399,142,36),"Учебный опыт","basic",false,false,14)
    if ui.active_key=="5011-24" and ui.series.reference_ready():
        ui.button(Rect2(34,443,142,36),"Запись 4,2 K   C","reference",false,false,14)
    elif ui.source_override and ui.active_key!="external":
        ui.button(Rect2(34,443,142,36),"Мой опыт","external",false,false,14)
    ui.draw_circle(Vector2(41,526),5,ORANGE)
    ui.t(54,531,"Слой %d"%live.layer,15,ORANGE,true)
    var d=deg_to_rad(live.angle)
    var arrow=ui.stage.camera.global_transform.basis.inverse()*Vector3(cos(d),0,-sin(d))
    var v=Vector2(arrow.x,-arrow.y)
    var a=Vector2(89,633)
    var p=a+69.*v
    var unit=v.normalized()
    if v.length()>.12:
        ui.draw_line(a,p,ORANGE,2.4,true)
        ui.draw_colored_polygon(PackedVector2Array([p+unit*7,p-unit*6+unit.orthogonal()*6,p-unit*6-unit.orthogonal()*6]),ORANGE)

static func footer(ui,live):
    var f=live.frame
    var label=("Продолжить" if live.paused else "Пауза") if live.active() else "Применить силу"
    ui.button(Rect2(32,731,190,45),label,"play",false,true,16)
    option(ui,Rect2(234,731,107,45),"Отмена","undo96",false,f.length==1 and not live.active())
    var x=368.
    var last=907.
    var t=2400-live.frame.remaining*10 if live.active() else f.elapsed_fs
    ui.t(x,746,"Сдвиг  %d   /   24"%maxi(1,ceili((f.length-1)/240.)+int(f.remaining==240)),15,WHITE,true)
    ui.right(last,746,"%d / 2 400 фс"%t,15,TEAL,true)
    ui.draw_line(Vector2(x,766),Vector2(last,766),LINE,5,true)
    ui.draw_line(Vector2(x,766),Vector2(lerpf(x,last,t/2400.),766),TEAL,5,true)
    ui.t(32,805,"Пробел   пауза     Z   отмена     R   сначала     N   новые скорости     H   подсказка",14,SOFT)
    ui.right(906,805,"Опыт  "+str(live.origin.seed),14,SOFT,true)
