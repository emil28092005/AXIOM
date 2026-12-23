extends RefCounted

const GRID=[16,32,64,128,256]
const LABELS=["Проба","Стандарт","Серия"]
const STEPS=[[50,150],[200,600],[1200,2400]]
const T_RECT=Rect2(94,362,545,36)
const P_RECT=Rect2(94,476,545,36)
var source:=0
var filename:=""
var engine:=""
var directory:=""
var seed_value:=76282001
var t:=160
var pascal:=21548
var resolution:=1
var length:=0
var pid:=-1
var delay:=0.
var current:=-1
var stopping:=false
var exiting:=false
var follow:=false
var arm:=1
var began:=false

func initialize(_ui):
    engine=OS.get_environment("AXIOM_ISOBAR_PROGRAM")

func busy()->bool:
    return pid>0

func preset(ui,k:int):
    t=roundi(ui.TEMP[k]*10.)
    pascal=roundi(ui.BAR[k]*1.e6)
    seed_value=76280001+1000*k+(100 if source==1 else 0)

func launch(ui,resume:=false):
    if busy():return
    if not FileAccess.file_exists(engine):
        ui.notify("Проверьте bin/axiom-isobar в AXIOM или SDK.",5.)
        return
    var folder=ui.sample.destination
    if DirAccess.make_dir_recursive_absolute(folder)!=OK:
        ui.notify("Не удалось создать каталог AXIOM для записи.")
        return
    var stamp=Time.get_datetime_string_from_system().replace(":","-")
    directory=folder.path_join("Pressure-"+stamp+"-"+str(OS.get_process_id())+"-"+str(Time.get_ticks_msec()))
    if DirAccess.dir_exists_absolute(directory):
        ui.notify("Имя папки уже занято. Запустите опыт ещё раз.")
        return
    var args:PackedStringArray
    if resume:
        if not ui.other or ui.other.final:
            ui.notify("Выберите незавершённый опыт AXN.")
            return
        arm=ui.other_side
        args=PackedStringArray(["--resume",ui.other.file,directory,"--watch"])
    else:
        var file=ui.sample.samples.path_join("hot.axp" if source==1 else "4K.axp") if source!=2 else filename
        if ui.sample.input_type(file)<0:
            ui.notify("Нужен готовый 4K.axp или hot.axp из лаборатории.")
            return
        var span=STEPS[length]
        args=PackedStringArray([file,directory,"%.1f"%(t/10.),"%.6f"%(pascal/1.e6),str(GRID[resolution]),str(span[0]),str(span[1]),str(seed_value),"--watch"])
    pid=OS.create_process(engine,args,false)
    if pid<=0:
        ui.notify("Не удалось запустить расчёт. Проверьте путь и права запуска.")
        return
    stopping=false
    follow=true
    delay=0.
    current=-1
    began=false
    ui.page(0)
    ui.curve=0
    ui.notify("Запущен расчёт. Исходная плотность берётся из файла.",1.5)

func pause():
    if not busy():return
    stopping=true
    if DirAccess.dir_exists_absolute(directory) and not FileAccess.file_exists(directory.path_join("cancel")):
        var f=FileAccess.open(directory.path_join("cancel"),FileAccess.WRITE)
        if f:
            f.store_line("pause")
            f.close()

func tick(ui,delta:float):
    if not busy():return
    delay-=delta
    if delay>0.:return
    delay=.28
    if stopping:pause()
    var path=directory.path_join("isobar.axn")
    var active=OS.is_process_running(pid)
    if FileAccess.file_exists(path):
        var stream=FileAccess.open(path,FileAccess.READ)
        if stream and stream.get_length()>60:
            stream.seek(56)
            var now=stream.get_32()
            stream.close()
            if now>current:
                var rec=ui.load_run(path,false)
                if rec:
                    current=rec.done
                    if not began or ui.other in ui.shown:
                        ui.present(rec,arm,follow)
                    else:
                        ui.other=rec
                        ui.other_side=arm
                    began=true
    if active:return
    var rc=OS.get_process_exit_code(pid)
    pid=-1
    stopping=false
    if exiting:
        ui.get_tree().quit()
        return
    if rc!=0 or not began:
        ui.notify("Расчёт прерван. Проверьте исходный файл и свободное место. Сохранённые кадры доступны в AXN.",7.)
    elif ui.other.final:
        ui.notify("Готово. Кадры и CSV записаны в "+directory.get_file()+".",6.)
    else:
        ui.notify("Пауза после "+str(ui.other.done)+" проходов. «Продолжить» сохранит результат отдельно.",5.)
    ui.queue_redraw()

func slide(ui,key:String,x:float):
    var f=clampf((x-T_RECT.position.x)/T_RECT.size.x,0.,1.)
    if key=="setT":
        t=40+roundi(f*160)
    elif key=="setP":
        pascal=roundi(1000.*(exp(f*log(5001.))-1.))
    ui.queue_redraw()

func handle(ui,id:String):
    if id.begins_with("pre"):
        preset(ui,int(id[-1]))
    elif id.begins_with("grid"):
        resolution=int(id[-1])
    elif id.begins_with("run"):
        length=int(id[-1])
        if length==2:resolution=3
    elif id.begins_with("side"):
        arm=int(id[-1])
    else:
        match id:
            "cold","hot":
                source=int(id=="hot")
                for k in 6:
                    if t==roundi(10.*ui.TEMP[k]) and pascal==roundi(1.e6*ui.BAR[k]):
                        preset(ui,k)
            "own":ui.browse(true)
            "tminus":t=maxi(40,t-1)
            "tplus":t=mini(200,t+1)
            "pminus":pascal=maxi(0,pascal-1000)
            "pplus":pascal=mini(5000000,pascal+1000)
            "atm":pascal=101325
            "seed":seed_value=randi_range(1,90000000)
            "launch":launch(ui)
    ui.queue_redraw()

func slider(ui,key:String,rect:Rect2,title:String,value:String,f:float,k:String):
    var r=rect
    var c=ui.SEA if k=="t" else ui.SUN
    ui.label(66,r.position.y-16,title,20,ui.WHITE,true)
    ui.label(784,r.position.y-15,value,23,c,true,1.)
    var x=lerpf(r.position.x,r.end.x,clampf(f,0.,1.))
    var y=r.get_center().y
    ui.draw_line(Vector2(r.position.x,y),Vector2(r.end.x,y),ui.LIGHT,7.,true)
    ui.draw_line(Vector2(r.position.x,y),Vector2(x,y),c,6.,true)
    ui.draw_circle(Vector2(x,y),9.,c,true,-1,true)
    ui.area(r.grow(6.),key,"Температура резервуара 4–20 K" if k=="t" else "Давление от 0 до 5 МПа. Шкала сгущена вблизи нуля.")
    ui.button(Rect2(674,y-19,51,38),"−",k+"minus","Уменьшить на 0,1 K." if k=="t" else "Уменьшить на 1 кПа.")
    ui.button(Rect2(735,y-19,51,38),"+",k+"plus","Увеличить на 0,1 K." if k=="t" else "Увеличить на 1 кПа.")

func draw(ui):
    ui.label(28,117,"Опыт с переменным объёмом",32,ui.WHITE,true)
    ui.label(1410,112,"96 молекул H₂    /    N, p, T",18,ui.DIM,true,1.)
    ui.box(Rect2(24,151,817,701),ui.PAPER,15,ui.BORDER)
    ui.box(Rect2(861,151,555,701),ui.PAPER,15,ui.BORDER)
    ui.label(64,196,"Начальное состояние",20,ui.WHITE,true)
    ui.button(Rect2(64,218,216,44),"Кристалл  ·  4,2 K","cold","Взять координаты и объём исходного кристалла.",source==0,ui.SEA,16)
    ui.button(Rect2(292,218,212,44),"Копия  ·  60 K","hot","Взять горячую ветвь из того же набора камер.",source==1,ui.SEA,16)
    ui.button(Rect2(516,218,271,44),"Выбрать свой AXP…","own","Открыть файл 4K.axp или hot.axp из своей сборки.",source==2,ui.SEA,16)
    var path="Файл   "+filename if source==2 else "Объём задаётся образцом. Квантовые пути стартуют из центроидов."
    ui.label(65,292,path,16,ui.DIM,false,0.,724.)
    slider(ui,"setT",T_RECT,"Температура",ui.deg(t/10.)+" K",(t-40.)/160.,"t")
    slider(ui,"setP",P_RECT,"Внешнее давление",ui.fmt(pascal/1000.,3)+" кПа",log(1.+pascal/1000.)/log(5001.),"p")
    ui.label(65,553,"Условия серии",17,ui.PALE,true)
    ui.button(Rect2(567,519,220,38),"1 атм   ·   101,325 кПа","atm","Задать одну стандартную атмосферу при текущей температуре.",pascal==101325,ui.SUN,15)
    var x=64
    for i in 6:
        var w=98 if i<5 else 183
        var on=roundi(10.*ui.TEMP[i])==t and roundi(ui.BAR[i]*1.e6)==pascal
        ui.button(Rect2(x,572,w,41),ui.NAMES[i],"pre"+str(i),"Выбрать "+ui.NAMES[i]+" при "+ui.fmt(1000.*ui.BAR[i],3)+" кПа.",on,ui.ICE,16)
        x+=w+10
    ui.label(65,661,"Срезы на молекулу",17,ui.PALE,true)
    for i in 5:
        ui.button(Rect2(64+i*147,680,135,42),str(GRID[i]),"grid"+str(i),"Больше срезов повышает вычислительную стоимость.",resolution==i,ui.ICE,17)
    ui.label(65,780,"Зерно выборки",16,ui.DIM)
    ui.label(272,781,str(seed_value),18,ui.WHITE,true)
    ui.button(Rect2(585,754,201,40),"Сменить зерно","seed","Новая последовательность случайных чисел.",false,ui.SEA,15)
    ui.label(895,196,"Длительность",21,ui.WHITE,true)
    for i in 3:
        var span=STEPS[i]
        ui.button(Rect2(896+i*165,219,153,43),LABELS[i],"run"+str(i),"Подготовка "+str(span[0])+", измерения "+str(span[1])+" проходов.",i==length,ui.ICE,16)
    var rows=[["Подготовка",str(STEPS[length][0])+" проходов"],["Измерения",str(STEPS[length][1])+" проходов"],["Запись",str(1+int((STEPS[length][0]+STEPS[length][1])/10.))+" кадр."],["Квантовый путь",str(GRID[resolution])+" срезов"]]
    for j in rows.size():
        ui.label(897,313+j*46,rows[j][0],17,ui.PALE)
        ui.label(1378,313+j*46,rows[j][1],18,ui.WHITE,true,1.)
    ui.draw_line(Vector2(896,484),Vector2(1377,484),ui.BORDER,1.)
    ui.label(896,529,"Куда поставить образец",18,ui.PALE,true)
    ui.button(Rect2(896,548,232,42),"Слева","side0","Сохранить правую запись для сравнения.",arm==0,ui.SEA,16)
    ui.button(Rect2(1140,548,237,42),"Справа","side1","Сохранить левую запись для сравнения.",arm==1,ui.SUN,16)
    ui.label(896,642,"Выполняется на процессоре",18,ui.WHITE,true)
    ui.label(896,676,"Короткая проба нужна для проверки настроек.",16,ui.DIM)
    ui.label(896,702,"Серию можно отложить и продолжить из AXN.",16,ui.DIM)
    ui.button(Rect2(896,742,481,62),"Начать расчёт     ↵","launch" if not busy() else "","Будет создан новый каталог. Записанные опыты сохранятся.",false,ui.SEA,20,true)
    ui.foot("Справочная плотность при выборе условий не передаётся в расчёт.    Esc   вернуться к ячейкам")
