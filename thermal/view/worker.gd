extends RefCounted

const Record=preload("res://record.gd")
const GRIDS=[16,32,64,128,256]
const DURATIONS=[[50,150],[200,600],[1000,2400]]
const SPEEDS=["Проба","Стандарт","Серия"]
const TEMP_RECT=Rect2(94,362,545,36)
const N_RECT=Rect2(94,468,545,36)
var temp:=165
var rho:=223
var p:=1
var length:=0
var seed_value:=62100401
var source:int=0
var samples:=""
var engine:=""
var destination:=""
var filename:=""
var directory:=""
var pause_file:=""
var hold
var monitor
var pid:=-1
var waiting:=0.
var delay:=0.
var startup:=true
var following:=true
var stopping:=false
var exiting:=false
var last_folder:=""
var slider:=""
var target:=1

func initialize():
    engine=OS.get_environment("AXIOM_THERMAL_PROGRAM")
    samples=OS.get_environment("AXIOM_THERMAL_SAMPLE")
    destination=OS.get_environment("AXIOM_THERMAL_HOME")
    if destination=="":
        destination=OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS)
        if destination=="":
            destination=OS.get_user_data_dir()
        destination=destination.path_join("AXIOM")
    if not samples:
        samples=ProjectSettings.globalize_path("res://../../sample/layers/free")
    if not engine:
        engine=ProjectSettings.globalize_path("res://../../bin/axiom-thermal")

func busy()->bool:
    return pid>0

func preset(which:int):
    temp=[50,84,100,127,165,165][which]
    rho=[261,261,260,259,223,259][which]
    seed_value=62100001+which*100 if source==0 else randi_range(1,90000000)
    if length==2:
        p=4 if temp<=65 else 3

func source_file()->String:
    if source==2:
        return filename
    return samples.path_join("hot.axp" if source==1 else "4K.axp")

func input_type(file:String)->int:
    var stream=FileAccess.open(file,FileAccess.READ)
    if not stream or stream.get_length()<124 or stream.get_length()>600000:
        return -1
    var b=stream.get_buffer(120)
    if b.size()!=120 or b.slice(0,8).get_string_from_ascii()!="AXPH0001":
        return -1
    var stage=b.decode_u32(8)
    if stage==7 and b.decode_u32(12)==256 and b.decode_u64(56)==1400 and is_equal_approx(b.decode_double(48),4.2):
        return 0
    if stage==4 and b.decode_u32(12)==16 and b.decode_u64(56)==900 and is_equal_approx(b.decode_double(48),60.):
        return 1
    return -1

func set_source(ui,file:String):
    if busy():
        ui.notify("Сначала завершите или остановите текущий расчёт.")
        return
    if input_type(file)<0:
        ui.notify("Нужен готовый 4K.axp или hot.axp для 96 молекул.")
        return
    filename=file
    source=2
    pause_file=""
    form(ui)

func show_pause(ui,file:String):
    if busy():
        ui.notify("Дождитесь окончания расчёта или остановите его.")
        return
    var f=FileAccess.open(file,FileAccess.READ)
    if f and f.get_length()>116 and f.get_length()<=64000000:
        var bytes=f.get_buffer(80)
        var entry=Record.new()
        if bytes.size()==80 and bytes.slice(0,8).get_string_from_ascii()=="AXTR0001" and entry.read_header(bytes) and bytes.decode_u32(64)<entry.steps and FileAccess.file_exists(file.get_base_dir().path_join("source.axp")):
            hold=entry
            hold.last_sweep=bytes.decode_u32(64)
            pause_file=file
            form(ui)
            return
    ui.notify("В папке нужны continue.axr и исходный source.axp.")

func form(ui):
    ui.auto_play=false
    ui.motion=false
    ui.section=2
    ui.queue_redraw()

func failed(ui,reason:String):
    pid=-1
    stopping=false
    waiting=0.
    if exiting:
        ui.get_tree().quit()
        return
    ui.notify(reason,7.)
    ui.queue_redraw()

func launch(ui):
    if busy():
        return
    if not FileAccess.file_exists(engine):
        ui.notify("Для запуска нужен bin/axiom-thermal из AXIOM или SDK.",6.)
        return
    if DirAccess.make_dir_recursive_absolute(destination)!=OK:
        ui.notify("Не удалось создать каталог AXIOM для записи.")
        return
    directory=destination.path_join("Heat-"+Time.get_datetime_string_from_system().replace(":","-")+"-"+str(OS.get_process_id())+"-"+str(Time.get_ticks_msec()))
    if DirAccess.dir_exists_absolute(directory):
        ui.notify("Имя папки уже занято. Запустите опыт ещё раз.")
        return
    var args:PackedStringArray
    if pause_file!="":
        args=PackedStringArray(["--resume",pause_file,directory])
    else:
        var path=source_file()
        if input_type(path)<0:
            ui.notify("Выберите корректный исходный файл 4K.axp или hot.axp.")
            return
        var span=DURATIONS[length]
        args=PackedStringArray([path,directory,"%.1f"%(temp/10.),"%.4f"%(rho/10000.),str(GRIDS[p]),str(span[0]),str(span[1]),str(seed_value),"--watch"])
    pid=OS.create_process(engine,args,false)
    if pid<=0:
        failed(ui,"Не удалось запустить расчёт. Проверьте путь к программе и права запуска.")
        return
    monitor=Record.new()
    monitor.chosen_name="custom"
    startup=true
    waiting=0.
    delay=0.
    following=true
    stopping=false
    ui.section=0
    ui.motion=false
    ui.auto_play=false
    ui.graph.metric=0
    ui.choose_mode(0)
    ui.notify("Подготовка путей…",1.4)

func request_stop():
    if not busy():
        return
    stopping=true
    if FileAccess.file_exists(directory.path_join("monitor.axt")):
        var f=FileAccess.open(directory.path_join("cancel"),FileAccess.WRITE)
        if f:
            f.store_line("pause")
            f.close()

func close(ui):
    if not busy():
        ui.get_tree().quit()
        return
    exiting=true
    request_stop()
    ui.notify("Сохраняю текущий опыт перед закрытием…",10.)

func process(ui,delta:float):
    if not busy():
        return
    delay-=delta
    if stopping:
        waiting+=delta
    if delay>0.:
        return
    delay=.18
    if stopping and not FileAccess.file_exists(directory.path_join("cancel")):
        request_stop()
    if OS.is_process_running(pid):
        if monitor.update(directory):
            if startup:
                ui.imported(monitor,1,true)
                startup=false
                pause_file=""
            if following and monitor in ui.shown:
                ui.t=monitor.last_sweep
            ui.update()
        if stopping and waiting>15.:
            # The worker may still be busy on a slow machine. Never discard a
            # checkpoint or terminate an unrelated PID.
            ui.notify("Дожидаюсь следующего сохранения…",3.)
        return
    var rc=OS.get_process_exit_code(pid)
    pid=-1
    stopping=false
    if exiting:
        ui.get_tree().quit()
        return
    if FileAccess.file_exists(directory.path_join("stopped")):
        last_folder=directory
        show_pause(ui,directory.path_join("continue.axr"))
        ui.notify("Расчёт отложен. Можно закрыть окно и открыть continue.axr позднее.",6.)
        return
    var rec=Record.new()
    if rc!=0 or not rec.open(directory):
        var retry=directory.path_join("continue.axr")
        if FileAccess.file_exists(retry):
            show_pause(ui,retry)
        failed(ui,"Расчёт прерван. Проверьте исходные данные и свободное место. "+rec.message)
        return
    pause_file=""
    last_folder=directory
    rec.chosen_name="custom"
    var visible=monitor in ui.shown
    ui.stored[7]=rec
    if visible:
        for i in 2:
            if ui.shown[i]==monitor:
                ui.shown[i]=rec
        if following:
            ui.t=ui.span()
    elif startup:
        ui.imported(rec,1,true)
    monitor=null
    if ui.section==2:
        ui.section=0
    ui.update()
    ui.notify("Готово. Расчёт записан в "+directory.get_file()+". Кнопка «Свой» открывает результат.",7.)

func control(ui,key:String):
    match key:
        "start":launch(ui)
        "quit-job":
            request_stop()
            ui.notify("Сохраняю текущее состояние…")
        "follow":
            following=true
            if not startup:
                ui.imported(monitor,1,true)
            ui.section=0
        "skip":
            pause_file=""
            hold=null
        "folder":
            if DirAccess.dir_exists_absolute(last_folder):
                OS.shell_open(last_folder)
        "from4":
            source=0
            seed_value=62100401
        "from60":
            source=1
            seed_value=62100601
        "own":ui.open_source()
        "newseed":seed_value=randi_range(1,90000000)
        "resetseed":seed_value=62100401 if source!=1 else 62100601
        "lessT":temp=maxi(40,temp-1)
        "moreT":temp=mini(300,temp+1)
        "lessN":rho=maxi(200,rho-1)
        "moreN":rho=mini(280,rho+1)
        _:
            if key.begins_with("grid"):
                p=int(key[-1])
            elif key.begins_with("duration"):
                length=int(key[-1])
                p=[1,2,4 if temp<=65 else 3][length]
            elif key.begins_with("set"):
                preset(int(key[-1]))
    ui.queue_redraw()

func slide(ui,x:float):
    if slider=="temp":
        temp=clampi(40+roundi((x-TEMP_RECT.position.x)*260./TEMP_RECT.size.x),40,300)
    if slider=="density":
        rho=clampi(200+roundi((x-N_RECT.position.x)*80./N_RECT.size.x),200,280)
    ui.queue_redraw()
func draw_slider(ui,key:String,rect:Rect2,title:String,value:String,fraction:float,suffix:String):
    var x=rect.position.x
    var y=rect.get_center().y
    ui.label(x,y-26,title,18,ui.PALE,true)
    ui.label(803,y-26,value,20,ui.SEA,true,1.)
    ui.box(Rect2(x,y-3,rect.size.x,6),ui.BORDER,3)
    ui.box(Rect2(x,y-3,rect.size.x*fraction,6),ui.SEA,3)
    var center=Vector2(x+rect.size.x*fraction,y)
    ui.draw_circle(center,10.,ui.SEA,true,-1,true)
    ui.draw_circle(center,4.,ui.PAPER,true,-1,true)
    ui.area(rect.grow(6.),key,"Перетащите ползунок. Кнопки «−» и «+» дают точный шаг.")
    ui.button(Rect2(683,y-19,54,38),"−","less"+suffix,"Уменьшить значение на один шаг.",false,ui.SEA,21)
    ui.button(Rect2(748,y-19,54,38),"+","more"+suffix,"Увеличить значение на один шаг.",false,ui.SEA,21)

func draw_form(ui):
    ui.label(28,124,"Новый опыт",32,ui.WHITE,true)
    ui.label(1414,119,"96 H₂    /    Постоянный объём",18,ui.DIM,false,1.)
    ui.box(Rect2(24,156,832,668),ui.PAPER,16,ui.BORDER)
    ui.box(Rect2(876,156,540,668),ui.PAPER,16,ui.BORDER)
    ui.label(88,209,"Исходный образец",19,ui.WHITE,true)
    ui.button(Rect2(88,229,213,42),"Кристалл   4,2 K","from4","Периодический образец free, полученный без направляющего поля.",source==0,ui.SEA,16)
    ui.button(Rect2(315,229,230,42),"Горячая копия   60 K","from60","Отдельная копия тех же 96 молекул при 60 K.",source==1,ui.SEA,16)
    ui.button(Rect2(559,229,243,42),"Выбрать AXP…","own","Открыть файл 4K.axp или hot.axp из лаборатории.",source==2,ui.SEA,16)
    ui.label(90,301,source_file().get_base_dir().get_file()+" / "+source_file().get_file(),15,ui.DIM,false,0.,715.)
    draw_slider(ui,"temp",TEMP_RECT,"Температура",ui.fmt(temp/10.,1)+" K",(temp-40.)/260.,"T")
    draw_slider(ui,"density",N_RECT,"Концентрация H₂",ui.fmt(rho/1.e4,4)+" Å⁻³",(rho-200.)/80.,"N")
    ui.label(88,558,"Длительность",19,ui.WHITE,true)
    for i in 3:
        var w=226
        var span=DURATIONS[i]
        ui.button(Rect2(88+244*i,576,w,42),SPEEDS[i]+"    "+str(span[0]+span[1]),"duration"+str(i),"Выбрать число проходов и подходящую сетку. Сетку можно изменить отдельно.",i==length,ui.ICE,16)
    ui.label(88,676,"Квантовые срезы",19,ui.WHITE,true)
    for i in 5:
        ui.button(Rect2(88+i*145,696,132,42),str(GRIDS[i]),"grid"+str(i),"Изменить число точек на каждом квантовом пути.",p==i,ui.ICE,16)
    ui.label(88,783,"Быстрые пробы показывают тенденцию. Для сравнения с опытом используйте серию.",15,ui.DIM,false,0.,728.)
    ui.label(914,208,"Повторить условия",20,ui.WHITE,true)
    for i in 6:
        var x=914+int(i%3)*158
        var y=229+int(i/3.)*53
        var title=ui.TEMPS[i]+" K" if i<5 else "Плотный"
        ui.button(Rect2(x,y,145,41),title,"set"+str(i),"Применить температуру и концентрацию. Исходный образец сохраняется.",false,ui.SEA,16)
    ui.draw_line(Vector2(914,356),Vector2(1377,356),ui.BORDER)
    var n=GRIDS[p]
    var span=DURATIONS[length]
    var rows=[["Точек на 96 путях",str(96*n)],["Прогрев",str(span[0])+" проходов"],
              ["Измерений",str(int(span[1]/10.))],["Плотность",ui.fmt(rho*.0001*2015.65006446/.602214076,2)+" кг/м³"]]
    for i in rows.size():
        ui.label(914,396+i*43,rows[i][0],17,ui.PALE)
        ui.label(1377,396+i*43,rows[i][1],18,ui.WHITE,true,1.)
    ui.draw_line(Vector2(914,556),Vector2(1377,556),ui.BORDER)
    ui.label(914,598,"Зерно",17,ui.PALE)
    ui.label(1377,598,str(seed_value),18,ui.WHITE,true,1.)
    ui.button(Rect2(914,620,219,38),"Случайное","newseed","Сменить поток случайных чисел.",false,ui.ICE,15)
    ui.button(Rect2(1147,620,230,38),"Исходное","resetseed","Вернуть зерно первого повтора при 16,5 K.",false,ui.ICE,15)
    ui.label(914,704,"Результат сохранится в отдельной папке.",15,ui.DIM)
    ui.button(Rect2(914,732,463,52),"Начать расчёт","start","Запустить реальную выборку. Правое окно будет обновляться каждые 10 проходов.",false,ui.SEA,19,true)
    ui.foot("Слева в сравнении останется прежний образец.    Esc  вернуться    Enter  начать")

func draw_job(ui):
    var active=busy()
    var record=monitor if active else hold
    ui.box(Rect2(287,151,866,594),ui.PAPER,16,ui.BORDER)
    var title="Расчёт идёт" if active else "Сохранённая точка"
    if stopping and active:
        title="Сохранение перед остановкой"
    ui.label(346,233,title,31,ui.WHITE,true)
    if record and record.steps>0:
        var sweeps=maxi(0,record.last_sweep)
        ui.label(346,293,ui.deg(record.temperature)+" K    ·    "+ui.fmt(record.density,4)+" Å⁻³    ·    "+str(record.beads)+" срезов",21,ui.PALE)
        ui.label(346,363,"Выполнено проходов",17,ui.DIM)
        ui.label(1094,363,"%d  /  %d"%[sweeps,record.steps],21,ui.SEA,true,1.)
        ui.box(Rect2(346,385,748,9),ui.BORDER,5)
        ui.box(Rect2(346,385,748.*sweeps/record.steps,9),ui.SEA,5)
    ui.label(346,456,"Папка опыта",15,ui.DIM)
    var path=directory if active else pause_file.get_base_dir()
    ui.label(346,492,path.get_file(),17,ui.WHITE,true,0.,739.)
    var desc="Остановка сохранит пути, журнал и состояние генератора." if active else "Продолжение будет записано в новую папку. Исходная точка сохранится."
    ui.label(346,545,desc,17,ui.PALE,false,0.,746.)
    if active:
        ui.button(Rect2(346,593,362,49),"Смотреть","follow","Следить за появлением новых кадров.",false,ui.SEA,17,true)
        ui.button(Rect2(727,593,367,49),"Сохранить и остановить","quit-job" if not stopping else "","Приостановить на ближайшем полном отсчёте.",false,ui.SUN,17)
    else:
        ui.button(Rect2(346,593,362,49),"Продолжить","start","Восстановить все переменные из continue.axr.",false,ui.SEA,17,true)
        ui.button(Rect2(727,593,367,49),"Другой опыт","skip","Вернуться к настройке нового расчёта.",false,ui.ICE,17)
    ui.label(346,687,"Для повторного открытия укажите файл continue.axr рядом с source.axp.",15,ui.DIM)
    ui.foot("Esc  к сравнению")

func draw(ui):
    if busy() or pause_file!="":
        draw_job(ui)
    else:
        draw_form(ui)
