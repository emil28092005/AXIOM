extends RefCounted
# Ensemble estimates are published separately from the interactive
# single-run histories. The reference table is never used by the sampler.
const KEYS=["T050","T084","T100","T127","T165","dense","restart"]
const TEMPS=[5.,8.4,10.,12.7,16.5,16.5,16.5]
const CONCS=[.0261,.0261,.026,.0259,.0223,.0259,.0223]
const AREA=Rect2(112,263,726,210)
var main:={}
var half:={}
var complete:=false
var selection:=4
var energy:=true
var classic:=false
var grid:=false
var number:=0
var method:=false

func read(path:String)->bool:
    main.clear()
    half.clear()
    var file=FileAccess.open(path,FileAccess.READ)
    if not file or file.get_length()>200000:
        return false
    var raw=JSON.parse_string(file.get_as_text())
    if not raw is Dictionary or raw.get("protocol")!="AXTHERM1" or not raw.get("series") is Array:
        return false
    number=0
    complete=raw.get("complete")==true
    for d in raw.series:
        if not d is Dictionary or not d.get("condition") in KEYS or not d.get("grid") in ["main","half"]:
            return false
        var k=KEYS.find(d.condition)
        if d.get("T_K")!=TEMPS[k] or d.get("n_A3")!=CONCS[k] or not (d.get("m") is float and 1<=d.m and d.m<=6):
            return false
        var target=main if d.grid=="main" else half
        if target.has(k):
            return false
        for key in ["K_virial_K","K_virial_K_se","site_A2","site_A2_se","exp_K_K","exp_sigma_K","exp_msd_A2","exp_sigma_A2","I006_slices","I006_slices_se","classical_K","P","gyration_A2","hcp","fcc"]:
            if not d.has(key) or not (d[key]==null or d[key] is float and is_finite(d[key]) and absf(d[key])<1000.):
                return false
            if d[key]==null and not (key.ends_with("_se") and d.m==1 or key.begins_with("site_") and k==6 or key.begins_with("exp_") and k>4 or key in ["exp_msd_A2","exp_sigma_A2"] and k==4):
                return false
        target[k]=d
        number+=int(d.m)
    return main.size()==7 and (not complete or half.size()==6 and number==66)

func display(ui,d:Dictionary,key:String,error:String,places:int)->String:
    if d[key]==null:
        return "—"
    var text=ui.fmt(d[key],places)
    if d[error]!=null:
        text+=" ± "+ui.fmt(d[error],places)
    return text

func posx(i:int)->float:
    var end=17.8 if energy else 13.9
    return AREA.position.x+AREA.size.x*(TEMPS[i]-4.)/(end-4.)

func range_y():
    return Vector2(.46,.58) if not energy else (Vector2(0.,80.) if classic else Vector2(56.,76.))

func posy(v:float)->float:
    var span=range_y()
    return AREA.end.y-AREA.size.y*clampf((v-span.x)/(span.y-span.x),0.,1.)

func dot(ui,x:float,v:float,dev,col:Color,kind:int):
    var at=Vector2(x,posy(v))
    if dev!=null:
        var y1=posy(v-dev)
        var y2=posy(v+dev)
        ui.draw_line(Vector2(x,y1),Vector2(x,y2),col,2.,true)
        for y in [y1,y2]:
            ui.draw_line(Vector2(x-5,y),Vector2(x+5,y),col,1.8,true)
    if kind==1:
        ui.draw_rect(Rect2(at-Vector2(5.,5.),Vector2(10,10)),col)
    elif kind==2:
        ui.draw_arc(at,5.,0,TAU,32,col,2.4,true)
    else:
        ui.draw_circle(at,5.4,col,true,-1,true)

func chart(ui):
    ui.box(Rect2(24,152,856,391),ui.PAPER,14,ui.BORDER)
    var end=5 if energy else 4
    var title="Поступательная энергия на H₂     K / kᵦ, K" if energy else "Средний квадрат смещения     ⟨u²⟩, Å²"
    ui.label(50,191,title,20,ui.WHITE,true)
    ui.button(Rect2(512,166,183,34),"Энергия","energy","Оценка кинетической энергии, исключая вращение и колебания связи.",energy,ui.SEA)
    ui.button(Rect2(705,166,151,34),"Смещение","msd","Смещение относительно исходных узлов. Доступно для твёрдых образцов.",not energy,ui.SEA)
    var axial=range_y()
    ui.draw_rect(Rect2(posx(selection)-34,AREA.position.y,68,AREA.size.y),Color(ui.ICE,.085))
    var intervals=4 if energy else 6
    for i in intervals+1:
        var v=lerpf(axial.x,axial.y,float(i)/intervals)
        var y=posy(v)
        ui.draw_line(Vector2(AREA.position.x,y),Vector2(AREA.end.x,y),ui.BORDER,1.)
        ui.label(AREA.position.x-14,y+5,ui.fmt(v,0 if energy else 2),14,ui.PALE,false,1.)
    var mark=[ui.SEA,ui.SUN,ui.ICE]
    var notes=["AXIOM","Нейтронный опыт","Вдвое меньше срезов" if grid else "Классика   3T/2"]
    for j in (3 if grid or classic else 2):
        var x=[116,280,548][j]
        var p=Vector2(x,226)
        if j==0:
            ui.draw_circle(p,5.2,mark[j],true,-1,true)
        elif j==1:
            ui.draw_rect(Rect2(p-Vector2(5,5),Vector2(10,10)),mark[j])
        else:
            ui.draw_arc(p,5.,0,TAU,30,mark[j],2.2,true)
        ui.label(x+13,232,notes[j],16,ui.PALE)
    var val="K_virial_K" if energy else "site_A2"
    for j in end:
        var x=posx(j)
        var d=main[j]
        var style="sample"+str(j)
        var tip="Сравнить оценки при "+ui.deg(d.T_K)+" K."
        ui.area(Rect2(x-37,AREA.position.y,74,AREA.size.y),style,tip)
        ui.button(Rect2(x-36,486,72,35),ui.deg(d.T_K)+" K",style,tip,j==selection,ui.ICE,15)
        dot(ui,x-11,d[val],d[val+"_se"],mark[0],0)
        if energy:
            dot(ui,x+4,d.exp_K_K,d.exp_sigma_K,mark[1],1)
        else:
            dot(ui,x+4,d.exp_msd_A2,d.exp_sigma_A2,mark[1],1)
        if energy and classic:
            dot(ui,x+19,d.classical_K,null,mark[2],2)
        elif grid and half.has(j):
            dot(ui,x+19,half[j][val],half[j][val+"_se"],mark[2],2)

func readout(ui):
    var d=main[selection]
    var x=904
    var right=1386
    var val="K_virial_K" if energy else "site_A2"
    var ref="exp_K_K" if energy else "exp_msd_A2"
    var re="exp_sigma_K" if energy else "exp_sigma_A2"
    var units=" K" if energy else " Å²"
    var places=2 if energy else 3
    var diff=(d[val]-d[ref])/d[ref]*100.
    ui.box(Rect2(x,152,512,391),ui.PAPER,14,ui.BORDER)
    ui.label(x+27,197,ui.deg(d.T_K)+" K",30,ui.WHITE,true)
    ui.label(right,193,"n = "+ui.fmt(d.n_A3,4)+" Å⁻³",17,ui.PALE,false,1.)
    ui.label(x+27,229,str(int(d.m))+" повт.   ·   "+str(int(d.P))+" срезов   ·   96 молекул",15,ui.DIM)
    ui.draw_line(Vector2(x+27,247),Vector2(right,247),ui.BORDER)
    for i in 3:
        var y=285+i*44
        var col=[ui.SEA,ui.SUN,ui.WHITE][i]
        ui.label(x+27,y,["AXIOM","Нейтронный опыт","Отклонение"][i],17,ui.PALE)
        var value=[display(ui,d,val,val+"_se",places)+units,display(ui,d,ref,re,1 if energy else 3)+units,
                ("+" if diff>0 else "")+ui.fmt(diff,2)+" %"][i]
        ui.label(right,y,value,20,col,true,1.)
    ui.draw_line(Vector2(x+27,393),Vector2(right,393),ui.BORDER)
    if grid and half.has(selection):
        var alt=half[selection]
        ui.label(x+27,427,str(int(alt.P))+" срезов",16,ui.PALE)
        ui.label(right,427,display(ui,alt,val,val+"_se",places)+units,17,ui.ICE,true,1.)
    elif classic and energy:
        ui.label(x+27,427,"Классика  3T/2",16,ui.PALE)
        ui.label(right,427,ui.fmt(d.classical_K,2)+" K",18,ui.ICE,true,1.)
    else:
        ui.label(x+27,426,"Тонкие линии показывают разброс опыта",15,ui.DIM)
        ui.label(x+27,448,"и стандартную ошибку среднего по повторам.",15,ui.DIM)
    ui.button(Rect2(x+26,476,223,40),"Сравнить сетки","grids" if half.size()>=5 else "","Увидеть результат на вдвое меньшем числе срезов.",grid,ui.ICE)
    ui.button(Rect2(x+260,476,222,40),"Показать 3T/2","classic" if energy else "","Энергия классической частицы без внутренних степеней свободы.",classic,ui.ICE)

func controls(ui):
    ui.box(Rect2(24,560,1392,260),ui.PAPER,14,ui.BORDER)
    ui.label(50,597,"Что меняют нагрев и расширение",22,ui.WHITE,true)
    ui.label(1388,596,"Усреднение по повторам",16,ui.DIM,false,1.)
    var x=[50,406,554,726,948,1150]
    var heads=["Условия","T, K","n, Å⁻³","K / kᵦ, K","Пик 006","Старт"]
    for i in x.size():
        ui.label(x[i],633,heads[i],15,ui.DIM,true)
    ui.draw_line(Vector2(50,644),Vector2(1388,644),ui.BORDER)
    var ids=[3,5,4,6]
    for j in 4:
        var k=ids[j]
        var d=main[k]
        var y=677+40*j
        var texts=[["До нагрева","Нагрев без расширения","Нагрев и расширение","Из горячего образца"][j],ui.deg(d.T_K),
            ui.fmt(d.n_A3,4),display(ui,d,"K_virial_K","K_virial_K_se",2),display(ui,d,"I006_slices","I006_slices_se",3),
            "60 K" if k==6 else "4,2 K"]
        for i in 6:
            ui.label(x[i],y,texts[i],16,ui.SEA if i==3 else (ui.PALE if i in [2,5] else ui.WHITE),i in [0,3])
        var tips=["Сравнить 12,7 K и 16,5 K при одной концентрации.","Сравнить два объёма при 16,5 K.",
                  "Сравнить оба изменения одновременно.","Сравнить холодный и горячий старты при 16,5 K."]
        ui.button(Rect2(1242,y-22,145,30),["Нагрев","Объём","Оба фактора","Два старта"][j],"ctrl"+str(j),tips[j],false,ui.SEA,14)

func draw_method(ui):
    ui.box(Rect2(24,106,1392,732),ui.PAPER,16,ui.BORDER)
    ui.label(66,170,"От зарядов к измерению",32,ui.WHITE,true)
    ui.button(Rect2(1178,135,194,44),"К сравнению","method","Вернуться к таблице.",true,ui.SEA,17)
    var desc=[
        ["01    Подготовка","В 24 камерах из 192 протонов и 192 электронов получены 96 молекул H₂.",
        "Из удачного образца без направляющего поля взяты кристалл при 4,2 K и отдельная копия при 60 K."],
        ["02    Подбор условий","Из работы Prisk и соавторов взяты пять пар значений температуры и концентрации.",
        "Число молекул, объём и температура заданы. Температуру плавления этот опыт не определяет."],
        ["03    Наблюдения","На каждое условие приходится шесть повторов по 3 400 проходов Монте-Карло.",
        "Первые 1 000 отведены на прогрев. За следующие 2 400 записано 240 измерений на повтор."],
        ["04    Разброс","Для AXIOM показана стандартная ошибка среднего по повторам, для эксперимента — разброс по статье.",
        "Погрешности потенциала, размера ячейки и числа срезов в эти интервалы не входят."],
        ["05    Границы","Потенциал Сильверы — Голдмана описывает взаимодействие центров параводорода.",
        "Срезы пути принадлежат одной молекуле. Они связаны между собой и относятся к мнимому времени."]]
    for i in desc.size():
        var y=237+108*i
        ui.label(66,y,desc[i][0],18,ui.SEA,true)
        ui.label(66,y+31,desc[i][1],18,ui.WHITE)
        ui.label(66,y+58,desc[i][2],18,ui.PALE)
    ui.label(66,798,"T. R. Prisk et al.   ·   Physical Review B 107, 094511 (2023)   ·   Таблица I   ·   doi.org/10.1103/PhysRevB.107.094511",16,ui.DIM)

func draw(ui):
    if method:
        draw_method(ui)
        ui.foot("Полный протокол находится в thermal/PROTOCOL.md. Нажмите Esc для возврата.")
        return
    ui.label(27,119,"Нейтронные измерения и расчёт",29,ui.WHITE,true)
    var state="66 цепочек" if complete else ("Промежуточные данные   ·   %d из 66"%number)
    ui.label(1212,116,state,17,ui.DIM if complete else ui.SUN,true,1.)
    ui.button(Rect2(1235,88,181,40),"Как считали","method","Подробнее об условиях опыта и границах точности.")
    chart(ui)
    readout(ui)
    controls(ui)
    ui.label(27,851,"T. R. Prisk и соавторы, Phys. Rev. B 107, 094511 (2023), табл. I. Измеренные T и n поданы на вход.",15,ui.PALE)
    ui.label(1414,851,"±   стандартная ошибка по повторам AXIOM",15,ui.DIM,false,1.)
    ui.foot("Выберите температуру на графике или откройте пару опытов в таблице.    Tab  сравнить    ← →  температура")

func press(ui,key:String):
    if key=="energy" or key=="msd":
        energy=key=="energy"
        if not energy:
            selection=mini(selection,3)
            classic=false
    elif key=="classic":
        classic=not classic
        grid=false
    elif key=="grids":
        grid=not grid
        classic=false
    elif key.begins_with("sample"):
        selection=int(key[-1])
    elif key=="method":
        method=not method
    elif key.begins_with("ctrl"):
        var which=[[3,5],[5,4],[3,4],[4,6]][int(key[-1])]
        ui.change(0,which[0])
        ui.change(1,which[1])
        ui.section=0
        ui.graph.metric=0
        ui.choose_mode(0)
        ui.seek(ui.span())
        ui.home()
    ui.queue_redraw()
