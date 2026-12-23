extends RefCounted

var job=-1
var next_update=0.
var status=""
var file=""
var pending=""
var finished=""
var tuning=false
var launch_delay=.5
var sigma=.31
var energy=1.8
var control=false
var form_basis=""
var slider=Rect2(1027,274,317,31)
var progress=0.
var begin=0

func reset(data):
    tuning=false
    launch_delay=data.delay
    energy=clampf(data.energy,.8,2.5)
    sigma=clampf(data.sigma,.23,.44)

func start(s):
    if job>0:
        s.notify("Предыдущий расчёт ещё идёт. Окно можно переключать.")
        return
    if not tuning:
        tuning=true
        s.playing=false
        return
    var folder=s.new_name("Пакет","")
    if folder=="":
        s.notify("Не удалось создать каталог опытов.")
        return
    var table=s.base.path_join("data/"+s.basis+".bin")
    var tool=s.base.get_base_dir().path_join("bin/axiom-wave")
    var args=PackedStringArray([table,folder,"--delay",str(launch_delay),"--energy",str(energy),
        "--sigma",str(sigma),"--length","32","--raw"])
    if control:
        args.append_array(PackedStringArray(["--verify","--reverse"]))
    job=OS.create_process(tool,args,false)
    if job<=0:
        s.notify("Не найден вычислитель Vulkan.")
        return
    form_basis=s.basis
    begin=Time.get_ticks_msec()
    pending=folder
    progress=0.
    next_update=0.
    status="Vulkan    ·    Подготовка волнового пакета"

func poll(s,dt):
    next_update-=dt
    if next_update>0.:return
    next_update=.4
    if OS.is_process_running(job):
        var path=pending.path_join("frames.csv")
        var handle=FileAccess.open(path,FileAccess.READ) if FileAccess.file_exists(path) else null
        if handle:
            if handle.get_length()<500000:
                var parts=handle.get_as_text().strip_edges().split("\n")
                if parts.size()>1:progress=clampf(parts[-1].get_slice(",",0).to_float()/88.,0.,1.)
        var text="Проверка обращения" if progress>=1. and control else "Пакет   "+s.fmt(88.*progress,0)+" / 88 фс"
        status="Vulkan    ·    "+form_basis+"    ·    "+text+"    ·    "+s.fmt((Time.get_ticks_msec()-begin)/1000.,0)+" с"
        s.queue_redraw()
        return
    var rc=OS.get_process_exit_code(job)
    job=-1
    var path=pending.path_join("motion.axw")
    if rc!=0 or not FileAccess.file_exists(path) or not FileAccess.file_exists(pending.path_join("checks.csv")):
        s.notify("Не удалось рассчитать пакет. Нужен Vulkan с поддержкой shaderFloat64 и место для записи.",8.)
        return
    finished=path
    if s.section==2 and tuning:
        s.load_input(path)
    s.notify("Расчёт завершён. Открыть можно через «Мои опыты»    "+path,7.)
    s.queue_redraw()

func set_delay(s,x):
    if job>0:return
    var t=clampf((x-slider.position.x)/slider.size.x,0.,1.)
    launch_delay=snappedf(32.*t-16.,.05)

func action(s,key,i):
    match key:
        "case":s.open_wave(i,s.time_fs())
        "both":
            s.show_classic=not s.show_classic
            s.paint()
        "range":
            s.view_range=i
            s.paint()
        "mode":s.selected_mode=i if i!=s.selected_mode else -1
        "tune":
            tuning=not tuning
            s.playing=false
        "read":
            if finished!="":s.load_input(finished)
        "arrive":launch_delay=clampf(snappedf(launch_delay+i*.05,.05),-16.,16.)
        "power":energy=clampf(snappedf(energy+.05*i,.05),.8,2.5)
        "width":sigma=clampf(snappedf(sigma+.01*i,.01),.23,.44)
        "check":control=not control

func pct(s,z):
    return s.fmt(z*100.,2)+" %"

func controls(s,w):
    s.label(692,164,"Задержка, фс",17,s.PALE,true)
    for i in 8:
        var d=s.TIMING[i]
        var col=s.SUN if d<0. else s.SEA
        s.button(Rect2(692+(i%2)*118,183+45*floori(i/2.),110,37),("+" if d>0 else "")+s.deg(d),"case."+str(i),
            "Открыть готовый расчёт. Энергия направленного движения 1,80 эВ на атом, ширина пакета 0,31 Å.",s.overlay_index==i,col,17)
    s.label(692,398,"Начальный пакет",17,s.WHITE,true)
    s.label(692,431,"На атом",15,s.DIM)
    s.label(920,431,s.fmt(w.energy,2)+" эВ",16,s.PALE,true,1.)
    s.label(692,461,"Разброс σ",15,s.DIM)
    s.label(920,461,s.fmt(w.sigma,2)+" Å",16,s.PALE,true,1.)
    s.label(692,491,"Задержка",15,s.DIM)
    s.label(920,491,s.fmt(w.delay,2)+" фс",16,s.PALE,true,1.)
    s.draw_line(Vector2(692,512),Vector2(920,512),s.BORDER,1.)
    s.label(692,550,"Классические ядра",17,s.WHITE,true)
    s.button(Rect2(692,566,228,37),"○    Маркер на карте","both","C    Классическая траектория с теми же средними координатами и скоростями без разброса.",s.show_classic,s.PALE,15)
    var r=s.match_shot.m.result
    var answer="разлёт" if r.outcome=="free" else "ещё неизвестен" if r.outcome=="pending" else "пара "+r.outcome[0]+"–"+r.outcome[1]
    s.label(692,636,"К "+s.deg(w.fs)+" фс",15,s.DIM)
    s.label(920,636,answer,16,s.WHITE,true,1.,154.)
    s.button(Rect2(692,682,228,37),"Открыть траекторию","transfer","Изучить траекторию классических ядер на том же временном интервале.",false,s.ICE,15)
    s.label(692,747,"Без начального разброса",14,s.DIM)

func signal_bar(s,x,y,title,f,color,tip):
    s.label(x,y,title,17,s.PALE)
    s.label(1391,y,pct(s,f),20,color,true,1.)
    s.box(Rect2(x,y+15,410,7),s.BORDER,3)
    if f>.0001:s.box(Rect2(x,y+15,410.*clampf(f,0.,1.),7),color,3)
    s.area(Rect2(x,y-20,410,46),"about",tip)

func spectrum(s,w,v):
    var m=w.levels
    var top=0.
    var biggest=0
    for j in m:
        var total=v[14+j]+v[14+j+m]
        if total>top:
            biggest=j
            top=total
    var peak=maxf(top,.05)
    var step=408./m
    var z=576.
    for j in m:
        var x=982.+j*step
        var region=Rect2(x,442,step,160)
        var a=v[14+j]
        var b=v[14+j+m]
        s.area(region,"mode."+str(j),"Уровень "+str(j)+"    ·    "+s.fmt(w.bound[j],5)+" эВ    ·    пара 1–2   "+pct(s,a)+"    ·    пара 2–3   "+pct(s,b))
        if region.has_point(s.cursor) or s.selected_mode==j:s.box(region,s.LIGHT,5)
        var width=step*.65
        var bar=x+(step-width)/2.
        if a>0:s.draw_rect(Rect2(bar,z-122.*a/peak,width,122.*a/peak),s.ICE)
        if b>0:s.draw_rect(Rect2(bar,z-122.*(a+b)/peak,width,122.*b/peak),s.SUN)
        s.label(x+.5*step,z+22,str(j),14,s.WHITE if s.selected_mode==j else s.DIM,s.selected_mode==j,.5)
    s.draw_line(Vector2(982,z),Vector2(1390,z),s.BORDER,1.)
    var index=s.selected_mode if s.selected_mode>=0 else biggest
    s.label(981,631,"v = "+str(index)+"    ·    "+s.fmt(w.bound[index],4)+" эВ",16,s.WHITE,true)
    s.label(1279,631,pct(s,v[14+index]),16,s.ICE,true,1.)
    s.label(1390,631,pct(s,v[14+index+m]),16,s.SUN,true,1.)
    var summary=s.fmt((v[11]+v[12])*100.,2)+" %"
    s.label(981,681,"Всего в связанных парах",18,s.PALE)
    s.label(1391,681,summary,22,s.SEA,true,1.)

func results(s,w):
    var v=w.frames[s.mark]
    s.label(981,120,"Доля пакета",21,s.WHITE,true)
    s.basis_row(1176,96)
    signal_bar(s,981,174,"H₂    ·    ядра 1 и 2",v[11],s.ICE,"Проекция на связанные состояния слева, третий атом дальше 10 Å от центра масс пары.")
    signal_bar(s,981,236,"H₂    ·    ядра 2 и 3",v[12],s.SUN,"Проекция на связанные состояния справа, первый атом дальше 10 Å от центра масс пары.")
    signal_bar(s,981,298,"Вне двух каналов",v[13],s.PALE,"Сюда входят ещё не разлетевшиеся ядра и состояния вне измеряемых каналов.")
    s.label(981,356,"Порог 10 Å от центра пары до третьего атома.",15,s.DIM,false,0.,411.)
    s.draw_line(Vector2(981,378),Vector2(1392,378),s.BORDER,1.)
    s.label(981,415,"Колебательные уровни H₂",18,s.WHITE,true)
    s.label(1391,416,"v",17,s.DIM,false,1.)
    spectrum(s,w,v)
    s.button(Rect2(981,708,205,43),"Свой расчёт" if job<=0 else "Идёт расчёт","tune","Выбрать энергию и ширину пакета. Для расчёта нужен Vulkan с shaderFloat64.",false,s.SEA,16,true)
    s.button(Rect2(1199,708,193,43),"Мой результат" if finished!="" else "Пример","read" if finished!="" else "reset","Показать последний результат или загрузить исходный пример.",false,s.ICE,16)

func parameter(s,y,title,value,button):
    s.label(981,y,title,16,s.PALE)
    for i in 2:
        s.button(Rect2(1192+i*160,y-24,40,34),"+" if i else "−",(button+(".1" if i else ".-1")) if job<=0 else "","",false,s.ICE,19)
    s.label(1292,y,value,16,s.WHITE,true,.5,119.)

func editor(s):
    s.label(981,120,"Новый пакет",20,s.WHITE,true)
    s.button(Rect2(1192,95,200,34),"К результатам","tune","Свернуть настройки. Текущий расчёт продолжит работу.",false,s.ICE,15)
    s.label(981,170,"Сетка 1024 × 1024    ·    32 Å    ·    88 фс",16,s.PALE)
    s.label(981,199,"H + H + H   ·   "+s.basis.replace("pvtz","pVTZ").replace("pvdz","pVDZ")+"   ·   старт с 9 Å",16,s.PALE)
    parameter(s,254,"Задержка справа",s.fmt(launch_delay)+" фс","arrive")
    s.draw_line(Vector2(slider.position.x,289),Vector2(slider.end.x,289),s.BORDER,5.)
    s.draw_circle(Vector2(slider.get_center().x+slider.size.x*launch_delay/32.,289),7.,s.SUN)
    s.label(981,295,"−16",14,s.DIM)
    s.label(1392,295,"+16",14,s.DIM,false,1.)
    if job<=0:s.area(slider,"wave_delay","Настройка задержки между прилётами в предположении свободного движения.")
    parameter(s,350,"На входящий атом",s.fmt(energy)+" эВ","power")
    parameter(s,402,"Разброс σ",s.fmt(sigma)+" Å","width")
    s.button(Rect2(981,433,411,39),"Проверить шаги и обращение времени","check" if job<=0 else "","Сравнить с ЦП и повторно пройти траекторию в обратном направлении. Это удлинит расчёт.",control,s.ICE,15)
    s.label(981,510,"Данные опыта и комплексная амплитуда",16,s.PALE)
    s.label(981,534,"займут около 30 МБ на диске.",16,s.PALE)
    s.button(Rect2(981,569,411,47),"Рассчитать на Vulkan     ↵" if job<=0 else "Идёт расчёт","go" if job<=0 else "","Вычисление требует shaderFloat64. Записанные пакеты можно смотреть и без вычислителя.",false,s.SEA,17,true)
    if job>0:
        s.box(Rect2(981,640,411,10),s.BORDER,5)
        if progress>0.:s.box(Rect2(981,640,411*progress,10),s.SEA,5)
        s.label(981,686,status,16,s.SEA,true,0.,411.)
        s.label(981,735,"Во время расчёта можно изучать другие опыты.",15,s.PALE,false,0.,411.)
    else:
        s.label(981,660,"Приближение Борна — Оппенгеймера",17,s.ICE,true)
        s.label(981,694,"Три ядра остаются на одной прямой.",16,s.PALE)
        s.label(981,722,"Расчёт идёт на одной электронной поверхности.",16,s.PALE,false,0.,411.)

func draw(s):
    var w=s.wave
    s.box(Rect2(24,80,918,696),s.PAPER,12,s.BORDER)
    s.label(47,118,"Расстояние 2–3, Å",19,s.WHITE,true)
    s.label(264,117,"|Ψ|²    ·    лог. шкала",16,s.PALE)
    for j in 3:
        s.button(Rect2(451+j*74,96,68,31),s.deg([w.length,12.,5.][j])+" Å","range."+str(j),"Масштаб обеих осей. Колесо мыши на карте тоже меняет масштаб.",j==s.view_range,s.SEA,14)
    s.label(378,765,"Расстояние 1–2, Å",16,s.WHITE,true,.5)
    controls(s,w)
    s.box(Rect2(958,80,458,696),s.PAPER,12,s.BORDER)
    if tuning:editor(s)
    else:results(s,w)
    if w.edge>1e-6 and not tuning:
        s.box(Rect2(975,331,425,42),s.LIGHT,5)
        s.label(1186,357,"Волна достигла края. Выводы ненадёжны.",16,s.ERROR,true,.5,413.)
