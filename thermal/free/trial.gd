extends RefCounted

var selected:=-1
var choice:=0
var custom:=""
var group:=0
var seed_value:=1
var source:=""
var job:=-1
var destination:=""
var status:=""
var delay:=0.
var saved:=""
var to_store=false
var open_charges=false
var settings=[40,20,800,10,20,1]
const DEFAULTS=[40,20,800,10,20,1]
const LIMITS=[[25,48,1],[5,100,5],[100,2000,50],[0,30,1],[2,50,1],[0,3,1]]
const SUB=[1,2,4,8]
const TUNE=Rect2(327,335,404,28)
const TITLES=["Ширина пакета σ","Сначала τ₁","Далее τ₂","Отключить через","Движение без отвода","Шаг после 500 фс"]
const TIPS=["Разброс по одной координате, стандартное отклонение плотности","Время затухания скорости в первые 500 фс","Время затухания скорости после первых 500 фс","При нуле отвод энергии не включается","Дополнительная длительность после отключения охлаждения","Для начальных 500 фс шаг автоматически вдвое меньше"]

func initialize(s):
    source=s.source
    seed_value=randi_range(1,90000000)

func busy():
    return job>0 or to_store

func launch(s):
    if busy() or not s.protect(s.physics):return
    s.remaining=0.
    if choice==1:
        var script=s.base.get_base_dir().get_base_dir().path_join("layers/charges.py")
        if not FileAccess.file_exists(script):
            s.notify("Не найден модуль исходных зарядов.")
            return
        destination=s.unique_name("Charges","")
        if destination=="":
            s.notify("Ошибка создания папки")
            return
        var args=["-B",script,destination,"--setup","--direct","--jobs","3"]
        if group==0:args.append_array(["--origin-seed",str(seed_value)])
        else:args.append_array(["--group","ABCD"[group-1]])
        job=OS.create_process("python3",PackedStringArray(args),false)
        if job<=0:
            s.notify("Не удалось запустить расчёт исходных камер.")
            return
        status="192 p⁺ и 192 e⁻   ·   сборка 24 камер…"
        s.queue_redraw()
    else:
        begin(s,source if choice==0 else custom)

func begin(s,path:String):
    if not s.protect(s.physics):return
    var w=s.recorder.new()
    if not w.load_world(path,0,settings[3]*1000,settings[0]*.01,settings[1],settings[2],SUB[settings[5]]):
        s.notify("Расчёт не начат.  "+w.error,7.)
        return
    if s.quantum:s.quantum.playing=false
    if s.game:s.game.pause()
    s.physics=w
    s.branch=-1
    s.marker=selected if selected>=0 and choice==2 else w.frames.front().outer
    selected=-1
    s.show_model(0,w)
    to_store=w.advance(int((settings[3]+settings[4])*50))
    if settings[3]==0:s.wide=true
    s.refresh()
    s.notify("Живой расчёт   ·   "+str(settings[3]+settings[4])+" пс")

func tick(s,dt):
    if job>0:
        delay+=dt
        if delay<.3:return
        delay=0.
        if OS.is_process_running(job):return
        var rc=OS.get_process_exit_code(job)
        job=-1
        status=""
        if rc>0 or not FileAccess.file_exists(destination.path_join("parents.csv")):
            s.notify("Расчёт зарядов прерван. Код завершения   "+str(rc),7.)
            return
        custom=destination
        choice=2
        if s.section==4:begin(s,custom)
        else:s.notify("Новые камеры готовы. Перейдите к своему опыту.",5.)
    if to_store and (not s.physics or not s.physics.pending and not s.physics.running):
        to_store=false
        if s.physics and s.physics.dirty:
            var path=s.physics.origin.path_join("vacuum.axu")
            if s.physics.origin==destination and not FileAccess.file_exists(path) and s.physics.save(path):
                s.saved=path
                saved=path
                s.notify("Новый образец   ·   "+path,7.)
            else:
                s.save(s.physics)
            s.queue_redraw()

func slide(s,key):
    if busy():return
    var j=int(key.right(1))
    var v=clampf((s.cursor.x-TUNE.position.x)/TUNE.size.x,0.,1.)
    var low=LIMITS[j][0]
    var high=LIMITS[j][1]
    var step=LIMITS[j][2]
    settings[j]=low+roundi(v*float(high-low)/step)*step

func invoke(s,key):
    if busy():return
    if key.begins_with("source"):choice=int(key.right(1))
    if key.begins_with("group"):group=int(key.right(1))
    if key=="seed":seed_value=randi_range(1,90000000)
    if key=="default":settings=DEFAULTS.duplicate()
    if key=="gas":settings[3]=0
    if key=="launch":launch(s)
    s.queue_redraw()

func paint(s):
    s.label(30,121,"Новый образец в вакууме",32,s.WHITE,true)
    s.label(31,157,"Меняйте подготовку и наблюдайте самосборку. Молекулы не привязаны к местам, расстояния между ними задаются силами.",18,s.PALE)
    s.box(Rect2(24,184,893,666),s.PAPER,12,s.BORDER)
    s.box(Rect2(934,184,482,666),s.PAPER,12,s.BORDER)
    s.label(51,228,"Начальные условия",21,s.WHITE,true)
    var names=["Камеры A","Из зарядов","Свои камеры"]
    var disabled=busy()
    for j in 3:
        s.button(Rect2(282+j*194,201,183,42),names[j],"source"+str(j) if not disabled else "",
            ["Готовые 24 камеры до сжатия","Повторно рассчитать все 192 захвата электрона и образование 96 H₂","Указать папку, где есть input/1, input/2, input/3"][j],choice==j,s.SEA,16)
    if choice==2:
        s.label(51,285,"Выберите папку 24 камер" if custom=="" else custom.get_file(),17,s.PALE,false,0.,548.)
        s.button(Rect2(648,257,205,43),"Открыть папку…","pick" if not disabled else "","Укажите папку эксперимента на 96 молекул",false,s.ICE)
    elif choice==1:
        s.label(51,285,"Seed   "+str(seed_value) if group==0 else "Группа  "+"ABCD"[group-1],17,s.PALE)
        s.button(Rect2(280,257,142,40),"Случайное","group0" if not disabled else "","Использовать новое начало",group==0)
        for k in 4:
            s.button(Rect2(432+k*55,257,45,40),"ABCD"[k],"group"+str(k+1) if not disabled else "","Повторить заданные исходные числа",group==k+1)
        s.button(Rect2(655,257,197,40),"Другое число","seed" if group==0 and not disabled else "","Поменять начальное число")
    else:
        s.label(51,285,"До первого сжатия   ·   24 независимые камеры по 4 H₂   ·   скорости сохранены",17,s.PALE)
    s.draw_line(Vector2(51,310),Vector2(891,310),s.BORDER)
    for i in 6:
        var v=settings[i]
        var y=350+i*64
        var col=s.SEA if i>=3 else s.ICE
        var rect=Rect2(327,y-14,404,28)
        s.label(52,y+6,TITLES[i],17,s.PALE)
        var span=rect.size.x
        var x=rect.position.x
        var t=(v-LIMITS[i][0])/float(LIMITS[i][1]-LIMITS[i][0])
        s.box(Rect2(x,y-3,span,6),s.BORDER,3)
        s.box(Rect2(x,y-3,span*t,6),col,3)
        s.draw_circle(Vector2(x+t*span,y),8,col,true,-1.,true)
        if not disabled:s.area(rect.grow(6),"tune"+str(i),TIPS[i])
        var text=str(v)+(" фс" if i<3 else " пс")
        if i==0:text=s.fmt(v*.01)+" Å"
        if i==5:text=s.fmt(1./SUB[v],3)+" фс"
        if i==3 and v==0:text="выкл."
        s.label(884,y+6,text,18,col,true,1.)
    s.button(Rect2(51,757,202,56),"Сбросить","default" if not disabled else "","Стандартная подготовка")
    s.button(Rect2(264,757,242,56),"Без охлаждения","gas" if not disabled else "","Отключить отвод тепла с самого начала")
    var ready=not disabled and (choice!=2 or custom!="")
    s.button(Rect2(519,757,368,56),"Вычисляется…" if disabled else "Начать расчёт    ↵","launch" if ready else "","Рассчитать образец с этими параметрами",false,s.SEA,18,true)
    s.label(961,232,"Протокол",22,s.WHITE,true)
    var n=settings[3]+settings[4]
    var info=[["Время опыта",str(n)+" пс"],["Кадров",str(n*50+1)],["Пар молекул","4 560"],
              ["Границы","нет"],["Давление извне","нет"],["Поле","нет"]]
    for i in info.size():
        s.label(961,278+i*42,info[i][0],17,s.PALE)
        s.label(1388,278+i*42,info[i][1],18,s.SEA,true,1.)
    s.draw_line(Vector2(961,521),Vector2(1389,521),s.BORDER)
    s.label(961,565,"Что значит τ",19,s.WHITE,true)
    var note=["До отключения скорость относительно","центра масс затухает в e раз за время τ.","Первый режим действует до 500 фс.","Затем остаётся более мягкое торможение.",
        "Размер пакета фиксирован. Ширина σ","влияет на притяжение и на кинетическую","энергию локализации."]
    for j in note.size():
        s.label(961,600+28*j+(12 if j>=4 else 0),note[j],17,s.PALE)
    if status!="":s.label(961,825,status,16,s.SUN,true,0.,420.)
