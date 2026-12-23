extends RefCounted

const AREA=Rect2(104,254,744,206)
const ORIGIN=["4K","hot"]
const COLUMNS=["rho_kg_m3","slice_006","p_mech_MPa"]
const UNITS=["кг/м³","","МПа"]
var index:=0
var metric:=0
var grid:=0
var topic:=0
var ok:=false
var records:={}
var all:={}
var number:=0
var nlimit:=0

func initialize(ui):
    var root=ui.base.path_join("results")
    var cfg=FileAccess.open(root.path_join("results.json"),FileAccess.READ)
    if not cfg or cfg.get_length()>200000:return
    var raw=JSON.parse_string(cfg.get_as_text())
    if not raw is Dictionary or raw.get("version")!=1 or raw.get("chains")!=66 or not raw.get("groups") is Array:
        return
    for d in raw.groups:
        if not d is Dictionary or not d.get("condition") in ui.TAGS or not d.get("start") in ORIGIN or not d.get("grid") in ["main","half"]:return
        var k=ui.TAGS.find(d.condition)
        var j=ORIGIN.find(d.start)
        var g=int(d.grid=="half")
        if (g==1 and not k in [0,2,4]) or d.get("replicas")!=(3 if g else 4) or d.get("P")!=(64 if g else 128):return
        if d.get("p_MPa")!=ui.BAR[k] or d.get("T_K")!=ui.TEMP[k]:return
        for key in ["rho_kg_m3","rho_kg_m3_se","p_mech_MPa","p_mech_MPa_se","slice_006","slice_006_se","drift_kg_m3","limited","reference_kg_m3","bias_pct"]:
            if key in ["reference_kg_m3","bias_pct"] and k==5:continue
            if not (d.get(key) is float and is_finite(d[key]) and absf(d[key])<1000000.):return
        if records.has(Vector3i(k,j,g)):return
        records[Vector3i(k,j,g)]=d
        number+=int(d.replicas)
        nlimit+=int(d.limited)
    if records.size()!=18 or number!=66:return
    var file=FileAccess.open(root.path_join("chains.csv"),FileAccess.READ)
    if not file or file.get_length()>300000:return
    var columns=file.get_csv_line()
    for key in ["name","rho_kg_m3","p_mech_MPa","slice_006"]:
        if not key in columns:return
    while file.get_position()<file.get_length():
        var row=file.get_csv_line()
        if row.size()!=columns.size():return
        var d={}
        for key in COLUMNS:
            var x=row[columns.find(key)]
            if not x.is_valid_float() or not is_finite(float(x)):return
            d[key]=float(x)
        all[row[0]]=d
    for k in records:
        var group=records[k]
        for j in int(group.replicas):
            var name=ui.source_path(k.x,k.y,j+1,k.z).get_base_dir().get_file()
            if not name in all:return
    ok=true

func choice(k:int,arm:int,g:int):
    return records[Vector3i(k,arm,g)]

func names()->Array:
    return [0,2,4] if grid else [0,1,2,3,4]

func error_bar(ui,pos:Vector2,size:float,tint:Color):
    var dy=Vector2(0,size)
    ui.draw_line(pos-dy,pos+dy,tint,2.,true)
    for y in [pos-dy,pos+dy]:
        ui.draw_line(y-Vector2(5,0),y+Vector2(5,0),tint,2.,true)
    ui.draw_circle(pos,6.,ui.PAPER,true,-1,true)
    ui.draw_circle(pos,4.7,tint,true,-1,true)

func pick_grid():
    grid=1-grid
    if not index in names():index=2

func key(ui,k:int):
    var order=names()
    if k in [KEY_LEFT,KEY_RIGHT]:
        index=order[posmod(order.find(index)+(1 if k==KEY_RIGHT else -1),order.size())]
    elif k in [KEY_ENTER,KEY_KP_ENTER]:
        ui.select_group(index,1,grid)
    elif k==KEY_G:pick_grid()
    elif k==KEY_M:topic=1-topic
    ui.queue_redraw()

func handle(ui,id:String):
    if id.begins_with("point"):
        index=int(id[-1])
    elif id.begins_with("value"):
        metric=int(id[-1])
        topic=0
    elif id.begins_with("rep"):
        ui.select_group(index,int(id[-1]),grid)
        ui.curve=metric
    elif id.begins_with("press"):
        ui.select_group(2,1,0,int(id[-1])+1)
        ui.curve=0
    elif id=="resolution":
        pick_grid()
    elif id=="method":
        topic=1-topic
    elif id=="shots":
        ui.select_group(index,1,grid)
        ui.curve=metric
    ui.queue_redraw()

func format(ui,d:Dictionary,k:String,n:int)->String:
    return ui.fmt(d[k],n)+"  ±  "+ui.fmt(d[k+"_se"],n)

func chart(ui):
    var names_now=names()
    var code=COLUMNS[metric]
    var rng=[Vector2(70,90),Vector2(0.,.55),Vector2(-.65,.65)][metric]
    var labels=["Плотность, кг/м³","Интенсивность 006","Давление, МПа"]
    var colors=[ui.SEA,ui.SUN,ui.ICE]
    if metric==2:
        for i in names_now:
            for j in 2:
                var d=choice(i,j,grid)
                var edge=absf(d[code])+d[code+"_se"]+.05
                if edge>rng.y:rng=Vector2(-edge,edge)
    ui.box(Rect2(24,147,864,374),ui.PAPER,14,ui.BORDER)
    ui.label(51,187,labels[metric],20,ui.WHITE,true)
    for j in 3:
        ui.button(Rect2(360+j*169,162,159,36),["Плотность","Пик 006","Давление"][j],"value"+str(j),"Сравнить средние и их стандартные ошибки.",metric==j,ui.SEA,15)
    for i in 3:
        if i==2 and metric==1:continue
        var title=["Старт 4,2 K","Старт 60 K","Жидкость  ·  NIST" if metric==0 else "Задано"][i]
        var p=Vector2(114+211*i,225)
        if i==2:ui.draw_rect(Rect2(p-Vector2.ONE*5,Vector2.ONE*10),colors[i])
        else:ui.draw_circle(p,5.,colors[i],true,-1,true)
        ui.label(p.x+15,p.y+5,title,15,ui.PALE)
    var dx=AREA.size.x/names_now.size()
    var x0=AREA.position.x+.5*dx
    var y0=AREA.end.y
    var scale=AREA.size.y/(rng.y-rng.x)
    var x=x0+dx*names_now.find(index)
    ui.box(Rect2(x-54,AREA.position.y,108,AREA.size.y),Color(ui.ICE,.07),0)
    for j in 5:
        var y=y0-.25*j*AREA.size.y
        var value=lerpf(rng.x,rng.y,.25*j)
        ui.draw_line(Vector2(AREA.position.x,y),Vector2(AREA.end.x,y),ui.BORDER,1.)
        ui.label(AREA.position.x-13,y+5,ui.fmt(value,0 if metric==0 else 2),14,ui.PALE,false,1.)
    for j in names_now.size():
        var k=names_now[j]
        x=x0+dx*j
        for s in 2:
            var d=choice(k,s,grid)
            var y=y0-(d[code]-rng.x)*scale
            error_bar(ui,Vector2(x+(-17 if s==0 else 17),y),scale*d[code+"_se"],colors[s])
        if metric!=1:
            var d=choice(k,0,grid)
            var target=d.reference_kg_m3 if metric==0 else d.p_MPa
            ui.draw_rect(Rect2(x-5,y0-(target-rng.x)*scale-5,10,10),ui.ICE)
        var tag="point"+str(k)
        ui.area(Rect2(x-.5*dx,AREA.position.y,dx,AREA.size.y),tag,"Выберите температуру, чтобы увидеть все повторы.")
        ui.button(Rect2(x-46,474,92,32),ui.NAMES[k],tag,"Выбрать "+ui.NAMES[k]+" и показать повторы.",k==index,ui.ICE,15)

func detail(ui):
    ui.box(Rect2(907,147,509,374),ui.PAPER,14,ui.BORDER)
    var cold=choice(index,0,grid)
    var hot=choice(index,1,grid)
    var code=COLUMNS[metric]
    var n=2 if metric==0 else 3
    ui.label(934,191,ui.NAMES[index],27,ui.WHITE,true)
    ui.label(1388,189,"При   "+ui.fmt(1000.*cold.p_MPa,3)+" кПа",18,ui.PALE,true,1.)
    ui.draw_line(Vector2(933,210),Vector2(1388,210),ui.BORDER)
    var prefix=UNITS[metric]
    if prefix:prefix="   ·   "+prefix
    var target=ui.fmt(cold.reference_kg_m3,3) if metric==0 else ("По срезам" if metric==1 else ui.fmt(cold.p_MPa,6))
    for j in 3:
        var y=248+j*45
        var title=["Из 4,2 K","Из 60 K",["Жидкость  ·  NIST","Осреднение","Задано"][metric]][j]
        var text=format(ui,cold if j==0 else hot,code,n) if j<2 else target
        ui.label(934,y,title+prefix,16,ui.PALE)
        ui.label(1388,y,text,19,[ui.SEA,ui.SUN,ui.ICE][j],true,1.)
    var info="Холодный старт минус горячий"
    var value=ui.fmt(cold[code]-hot[code],n)
    ui.label(934,389,info,15,ui.DIM)
    ui.label(1388,390,value,19,ui.WHITE,true,1.)
    if metric==0:
        ui.label(934,430,"К таблице",15,ui.DIM)
        for j in 2:
            var d=choice(index,j,grid)
            ui.label(1224+164*j,431,("+" if d.bias_pct>0 else "")+ui.fmt(d.bias_pct,2)+" %",17,ui.TINT[j],true,1.)
    else:
        ui.label(934,430,"Число срезов",15,ui.DIM)
        ui.label(1388,431,str(int(cold.P)),17,ui.WHITE,true,1.)
    ui.button(Rect2(934,455,454,44),"Показать ячейки при "+ui.NAMES[index],"shots","Открыть первую пару.",false,ui.SEA,16,true)

func replicates(ui):
    ui.box(Rect2(24,539,710,276),ui.PAPER,14,ui.BORDER)
    var code=COLUMNS[metric]
    var n=2 if metric==0 else 3
    var unit=UNITS[metric]
    ui.label(51,578,"Все повторы при "+ui.NAMES[index]+("    ·    "+unit if unit else ""),21,ui.WHITE,true)
    ui.label(51,615,"Пара",15,ui.DIM,true)
    for j in 2:
        ui.label(285+j*210,615,["Из 4,2 K","Из 60 K"][j],15,ui.DIM,true,1.)
    ui.draw_line(Vector2(51,630),Vector2(707,630),ui.BORDER)
    for rep in (3 if grid else 4):
        var y=662+43*rep
        ui.label(52,y,"0"+str(rep+1),17,ui.PALE,true)
        for arm in 2:
            var id=ui.source_path(index,arm,rep+1,grid).get_base_dir().get_file()
            ui.label(285+arm*210,y,ui.fmt(all[id][code],n),18,ui.TINT[arm],true,1.)
        ui.button(Rect2(551,y-25,154,33),"Открыть","rep"+str(rep+1),"История обеих ячеек в этом повторе.",false,ui.ICE)
    ui.box(Rect2(753,539,663,276),ui.PAPER,14,ui.BORDER)
    ui.label(780,578,"Сжатие при 16 K",21,ui.WHITE,true)
    ui.label(1388,578,"128 срезов   ·   кг/м³",15,ui.DIM,true,1.)
    for j in 2:
        var y=636+j*68
        ui.label(780,y,["Из 4,2 K","Из 60 K"][j],16,ui.PALE,true)
        for k in 2:
            var x=948+188*k
            if j==0:
                ui.label(x,606,["21,548 кПа","1 МПа"][k],15,ui.DIM,true,.5)
            var d=choice(2 if k==0 else 5,j,0)
            ui.label(x,y,format(ui,d,"rho_kg_m3",2),17,ui.TINT[j],true,.5)
        ui.button(Rect2(1241,y-26,147,35),"Сравнить","press"+str(j),"Сравнить два давления при одном старте.",false,ui.TINT[j])
    ui.draw_line(Vector2(780,736),Vector2(1388,736),ui.BORDER)
    ui.label(780,768,"Здесь меняется давление при одной температуре.",16,ui.PALE)
    ui.label(780,793,"Условия контрольного сжатия заданы отдельно.",15,ui.DIM)

func method(ui):
    ui.box(Rect2(24,147,1392,664),ui.PAPER,14,ui.BORDER)
    var items=[
        ["01","Вход","N = 96 и температура резервуара. Для 14–18 K задано давление насыщения из таблицы 13.",
            "При 16 K есть дополнительный опыт с внешним давлением 1 МПа."],
        ["02","Объём","Периоды ячейки меняются вместе, форма сохраняется. Плотность определяет выборка.",
            "Пробуются сдвиги центров, участки путей и объём. Справочную плотность читаем после расчёта."],
        ["03","Два старта","Из одного набора 192 протонов и 192 электронов подготовлены два разных состояния.",
            "Каждый квантовый путь начинается в центроиде H₂. Начальный объём берётся из файла."],
        ["04","Серия","На каждом старте 4 повтора с 128 срезами. Для 14, 16 и 18 K ещё 3 повтора с 64 срезами.",
            "После 1 200 проходов подготовки берём 240 измерений, каждое через 10 проходов."],
        ["05","Разброс","Для каждого повтора делим массу на средний объём. Показываем среднее по повторам и его ошибку.",
            "Кадры коррелированы. Ошибка по повторам не учитывает ограничения модели и выбор исходного образца."],
        ["06","Границы","Концентрация ограничена интервалом 0,018–0,036 Å⁻³. Выходов при измерениях   "+str(nlimit)+".",
            "Модель исследует плотную ветвь. По этому расчёту нельзя установить точку плавления или испарения."]]
    for j in items.size():
        var y=196+j*106
        var item=items[j]
        ui.label(56,y,item[0],18,ui.DIM,true)
        ui.label(125,y,item[1],20,ui.SEA,true)
        ui.label(336,y,item[2],18,ui.WHITE,false,0.,1040.)
        ui.label(336,y+32,item[3],17,ui.PALE,false,0.,1040.)
        if j<items.size()-1:
            ui.draw_line(Vector2(56,y+63),Vector2(1384,y+63),ui.BORDER)

func draw(ui):
    ui.label(27,114,"Параводород при заданном давлении",29,ui.WHITE,true)
    if not ok:
        ui.label(720,460,"Сводка недоступна. Проверьте results.json и chains.csv.",20,ui.ERROR,true,.5)
        ui.foot("Вернуться к записям   Tab")
        return
    ui.label(972,110,str(number)+" расчётов",16,ui.DIM,true,1.)
    ui.button(Rect2(997,83,195,40),"Срезов   "+str(64 if grid else 128),"resolution" if topic==0 else "","Переключить между 128 и 64 срезами. Клавиша G.",grid==1,ui.ICE,16)
    ui.button(Rect2(1204,83,212,40),"Как считали" if topic==0 else "Назад к сводке","method","Условия, источники и ограничения. Клавиша M.",topic==1,ui.SEA,16)
    if topic==1:method(ui)
    else:
        chart(ui)
        detail(ui)
        replicates(ui)
    ui.label(27,848,"NIST   ·   Leachman и др., 2009, табл. 13. Сравнение с уравнением состояния жидкого параводорода.",15,ui.PALE)
    ui.label(1414,848,"±    стандартная ошибка по повторам",15,ui.DIM,false,1.)
    ui.foot("← →   температура       Enter   первая пара       G   число срезов       M   метод       Tab   вернуться к ячейкам")
