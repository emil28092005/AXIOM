extends RefCounted

var curves=[]
var mi=0.
var ma=0.
var lags=Rect2()
var energies=Rect2(1027,371,317,31)

func build_data(s,data):
    var frame=data.f
    var names=[3,4,5] if data.m.atoms.length()==3 else [3,4]
    if s.curve==1:names=[12,11,0]
    var chart=s.PLOT
    mi=data.x0 if s.curve==0 else 0.
    ma=data.x1 if s.curve==0 else 0.
    if s.curve==1:
        for i in data.count:
            mi=minf(mi,frame[i*20+11])
            ma=maxf(ma,maxf(frame[i*20+11],frame[i*20+12]))
    var step=1.
    while ma-mi>20.*step:step*=2.
    mi=floorf(mi/step-.16)*step
    ma=ceilf(ma/step+.16)*step
    curves.clear()
    for j in names:
        var line=PackedVector2Array()
        var every=maxi(1,floori(data.count/3500.))
        for i in range(0,data.count,every):
            var v=frame[i*20+j] if j!=0 else data.m.result.energy_eV
            line.append(chart.position+chart.size*Vector2(float(i)/(data.count-1),(ma-v)/(ma-mi)))
        curves.append(line)

func plot(s,q):
    s.box(Rect2(24,566,918,210),s.PAPER,12,s.BORDER)
    var p=s.PLOT
    var left=p.position.x
    var right=p.end.x
    var top=p.position.y
    var bottom=p.end.y
    s.button(Rect2(44,575,186,34),"Координата, Å" if s.curve==0 else "Энергия, эВ","curve","Сменить график. Кинетическая и потенциальная энергия рассчитаны для всех ядер.",true,s.PALE,16)
    var tags=["Ядро 1","Ядро 2","Ядро 3"] if s.curve==0 else ["Кинетическая","Потенциальная","Полная"]
    var colors=[s.ICE,s.SEA,s.SUN]
    var x=267
    for i in curves.size():
        s.draw_circle(Vector2(x,592),4.5,colors[i])
        s.label(x+13,598,tags[i],15,colors[i],true)
        x+=124 if s.curve==0 else 172
    s.label(902,598,"Время, фс",15,s.DIM,false,1.)
    for j in 6:
        var u=lerpf(left,right,j/5.)
        s.draw_line(Vector2(u,top),Vector2(u,bottom),s.BORDER,1.)
        s.label(u,754,s.deg(q.fs*j/5.),14,s.PALE,false,.5)
    for v in [mi,0.,ma]:
        var y=lerpf(bottom,top,(v-mi)/(ma-mi))
        s.draw_line(Vector2(left,y),Vector2(right,y),s.DIM if v==0. else s.BORDER,1.)
        s.label(left-16,y+5,s.deg(v),14,s.PALE,false,1.,56.)
    var c=q.m.result.confirmed_fs
    if c!=null:
        var z=lerpf(left,right,c/q.fs)
        s.draw_dashed_line(Vector2(z,top-5),Vector2(z,bottom+1),Color(s.SUN,.7),1.25,4.)
    var u=lerpf(left,right,s.time_fs()/q.fs)
    s.draw_line(Vector2(u,top-5),Vector2(u,bottom+1),s.WHITE,1.2)
    for i in curves.size():
        s.draw_polyline(curves[i],colors[i],1.85,true)
        var v=curves[i][roundi(s.time_fs()*(curves[i].size()-1)/q.fs)]
        s.draw_circle(v,4.,colors[i])
    s.area(p.grow(6.),"trajectory","Выбрать момент. Жёлтая черта отмечает момент, когда исход уже можно подтвердить.")

func value(s,x,title,number,color,w=155.):
    s.label(x,483,title,15,s.DIM,false,0.,w)
    s.label(x,520,number,22,color,true,0.,w)

func view(s,q):
    var r=s.stage.r
    s.box(Rect2(24,80,918,470),s.PAPER,12,s.BORDER)
    var mode=s.material_view if s.density else 0
    var header=["Классические ядра","Проекция плотности","Сечение плотности"][mode]
    s.label(47,120,header,23,s.WHITE,true)
    var tag="Å" if mode==0 else "e⁻ / Å²" if mode==1 else "e⁻ / Å³"
    s.label(342,120,tag,17,s.PALE)
    var labels=["Ядра","Проекция","Сечение","Линии"]
    for i in 4:
        var active=i==0 or (s.density and (i!=3 or mode!=0))
        var tip=["Маркер показывает положение ядра. Диаметры выбраны для наглядности.",
            "Интеграл электронной плотности вдоль луча зрения, логарифмический цвет. Колесо меняет яркость.",
            "Плоскость через три ядра. Цвет показывает логарифм электронной плотности.",
            "Соседние линии соответствуют значениям плотности, отличающимся в десять раз."][i]
        s.button(Rect2(458+i*118,96,109,35),labels[i],("view."+str(i) if i<3 else "contours") if active else "",tip,mode==i or (i==3 and active and s.contours),s.SEA,15)
    var count=q.m.atoms.length()
    for j in count-1:
        var x=47+173*j
        var col=s.ICE if j==0 else s.SUN
        value(s,x,"Пара "+str(j+1)+"–"+str(j+2)+("   •" if s.focus==j else ""),s.fmt(r[4+j]-r[3+j],3)+" Å",col)
        s.area(Rect2(x-8,458,160,79),"focus."+str(j),"Щелчок приближает выбранную пару. Повторный щелчок вернёт все ядра.")
    if count==2:
        value(s,220,"Ядер","2",s.PALE)
    value(s,393,"Потенциальная",s.fmt(r[11],3)+" эВ",s.SEA)
    value(s,570,"Кинетическая",s.fmt(r[12],3)+" эВ",s.ICE)
    value(s,754,"Полная",s.fmt(r[11]+r[12],3)+" эВ",s.WHITE)

func outcome(s,q):
    var m=q.m.result
    var result=m.outcome
    if result in ["12","23"]:
        var tag="HD" if "D" in q.m.atoms and "H" in q.m.atoms else "D₂" if "D" in q.m.atoms else "H₂"
        if q.m.atoms[int(result[0])-1]==q.m.atoms[int(result[1])-1]:
            tag="H₂" if q.m.atoms[int(result[0])-1]=="H" else "D₂"
        return tag+"   ·   "+result[0]+"–"+result[1]
    if result=="pending":return "Исход не определён"
    return "Разлёт атомов"

func scale_for(s):
    return 20. if s.section==1 else 80.

func set_lag(s,x):
    var u=clampf((x-lags.position.x)/lags.size.x*2.-1.,-1.,1.)
    s.adjust_delay(signf(u)*u*u*scale_for(s))

func set_energy(s,x):
    var t=clampf((x-energies.position.x)/energies.size.x,0.,1.)
    s.chosen_energy=snappedf(lerpf(.05,2.50,t),.025)

func slider(s,rect,value,key,tip,color):
    var y=rect.get_center().y
    var left=rect.position.x
    var right=rect.end.x
    var mid=rect.get_center().x if key=="lags" else left
    var x=lerpf(left,right,clampf(value,0.,1.))
    var prefix="energy" if key=="energys" else "delay"
    for j in 2:
        s.button(Rect2(981+j*371,y-15,40,30),"+" if j else "−",prefix+(".1" if j else ".-1"),tip,false,s.PALE,19)
    s.draw_line(Vector2(left,y),Vector2(right,y),s.BORDER,5.)
    s.draw_line(Vector2(mid,y),Vector2(x,y),color,5.)
    if key=="lags":
        s.draw_line(Vector2(mid,y-8),Vector2(mid,y+8),s.PALE,1.)
    s.draw_circle(Vector2(x,y),7.,color)
    s.area(rect,key,tip)

func delay(s,top):
    var d=s.target_delay()
    s.label(981,top,"Задержка справа",17,s.PALE)
    s.label(1392,top,("+" if d>0 else "")+s.fmt(d,2)+" фс",21,s.WHITE,true,1.)
    lags=Rect2(1035,top+14,303,31)
    var v=.5+.5*signf(d)*sqrt(absf(d)/scale_for(s))
    slider(s,lags,v,"lags","Положительное значение задерживает правый атом. Отрицательное — левый.",s.SUN)
    s.button(Rect2(981,top+57,104,34),"Одновременно","zero","Задать одновременное прибытие в отсутствие сил.",false,s.ICE,14)
    s.button(Rect2(1093,top+57,136,34),"Сменить знак","swap","Поменять очерёдность ударов.",false,s.ICE,14)
    s.button(Rect2(1237,top+57,155,34),"Шаг  "+s.fmt(s.STEPS[s.increment],2)+" фс","increment","Сменить шаг клавиш ↑ ↓ и кнопок − и +. Интегратор остаётся прежним.",true,s.PALE,14)

func lab(s,q):
    var m=q.m
    var d=m.result
    s.label(981,120,"Итог траектории",20,s.WHITE,true)
    s.basis_row(1176,96)
    var color=s.SEA if d.outcome in ["12","23"] else s.SUN
    s.label(981,168,outcome(s,q),26,color,true,0.,309.)
    s.label(1392,165,s.fmt(d.confirmed_fs,1)+" фс" if d.confirmed_fs!=null else "—",17,s.PALE,false,1.)
    if d.internal_eV!=null:
        s.label(981,201,"Внутри пары  "+s.fmt(d.internal_eV,3)+" эВ",16,s.PALE)
        if d.outgoing_eV!=null:s.label(1392,201,"Отлёт  "+s.fmt(d.outgoing_eV,3)+" эВ",16,s.SUN,false,1.)
    else:
        var text="Пока скорости и расстояния не дают ответа." if d.outcome=="pending" else "Ни одна пара не удержалась."
        if m.direction==-1:text="Обратный опыт. Все скорости изменили знак."
        s.label(981,201,text,16,s.PALE,false,0.,410.)
    s.draw_line(Vector2(981,228),Vector2(1392,228),s.BORDER,1.)
    s.label(981,265,"Условия следующего удара",18,s.WHITE,true)
    for i in s.ELEMENTS.size():
        s.button(Rect2(981+i*69.5,284,63,36),s.ELEMENTS[i],"element."+str(i),"H — водород, D — дейтерий. HH оставляет два атома. Замена изотопа меняет массу.",s.elements==s.ELEMENTS[i],s.ICE,15)
    s.label(981,354,"На входящий атом",17,s.PALE)
    s.label(1392,354,s.fmt(s.chosen_energy,3)+" эВ",20,s.WHITE,true,1.)
    energies=Rect2(1035,370,303,31)
    slider(s,energies,(s.chosen_energy-.05)/2.45,"energys","Кинетическая энергия каждого налетающего атома. При двух атомах движется только первый.",s.ICE)
    if s.elements.length()==3:delay(s,440)
    else:
        s.label(981,452,"Контроль без третьего атома",20,s.SEA,true)
        s.label(981,483,"Второй атом неподвижен. Никакого отвода",16,s.PALE)
        s.label(981,508,"тепла или излучения при столкновении нет.",16,s.PALE)
    s.button(Rect2(981,553,411,45),"Рассчитать удар     ↵","go","Enter    Сделать новый расчёт. Пробел воспроизводит результат.",false,s.SEA,18,true)
    s.button(Rect2(981,608,235,38),"Вперёд" if m.direction<0 else "Обратный опыт","back","R    Развернуть скорости в конечной точке и вновь интегрировать уравнения движения.",m.direction<0,s.SUN,16)
    var extend=d.outcome=="pending" and m.fs<2400
    s.button(Rect2(1225,608,167,38),"Дольше" if extend else "Пример","extend" if extend else "reset","Увеличить время расчёта." if extend else "Z    Загрузить столкновение с полным расчётом электронной плотности.",false,s.ICE,16)
    s.draw_line(Vector2(981,665),Vector2(1392,665),s.BORDER,1.)
    var caption=m.atoms+"    ·    "+s.fmt(m.energy,3)+" эВ    ·    "+s.fmt(m.delay,2)+" фс"
    s.label(981,697,"На экране",16,s.DIM)
    s.label(1392,697,caption,16,s.PALE,true,1.,314.)
    var tag="FCI в 201 кадре. Ядра классические." if s.density else "Для этой записи есть только ядра и силы."
    var col=s.SEA if s.density else s.PALE
    if s.chosen_energy!=m.energy or s.chosen_delay!=m.delay or s.elements!=m.atoms:
        var guess=s.forecast()
        if guess!="":
            tag="При этих условиях    "+{"12":"связь 1–2","23":"связь 2–3","pending":"исход ещё не определён","free":"разлёт"}[guess]
            col=s.SUN
    s.label(981,738,tag,16,col,false,0.,409.)

func game(s,q):
    var rule=s.LEVELS[s.level]
    s.label(981,120,"Задача   "+str(s.level+1)+" / 3",21,s.WHITE,true)
    for i in 3:
        s.button(Rect2(1228+i*57,96,50,34),str(i+1)+(" ✓" if s.wins[i] else ""),"level."+str(i),"Выбрать задачу. "+s.LEVELS[i][0]+".",i==s.level,s.SEA,16)
    s.label(981,173,rule[0],26,s.WHITE,true)
    var phrase="Свяжи ядра "+rule[3][0]+" и "+rule[3][1]+". Энергия связи"
    s.label(981,208,phrase,18,s.PALE)
    s.label(981,235,("от "+s.fmt(rule[4],3)+" до "+s.fmt(rule[5],3) if rule[5]<1. else "не менее "+s.fmt(rule[4],2))+" эВ.",18,s.PALE)
    s.label(981,283,rule[1]+"   ·   по "+s.fmt(rule[2])+" эВ   ·   "+("cc-pVTZ" if s.basis=="cc-pvtz" else "cc-pVDZ"),18,s.ICE,true)
    delay(s,336)
    s.button(Rect2(981,449,277,46),"Проверить    ↵","go","Изменить начальные положения и заново рассчитать движение.",false,s.SEA,18,true)
    s.button(Rect2(1268,449,124,46),"Подсказка","hint","H    Показать возможное решение.",false,s.ICE,15)
    s.box(Rect2(981,517,411,130),s.LIGHT,10,s.BORDER)
    s.label(999,551,outcome(s,q),20,s.WHITE,true,0.,235.)
    s.label(1373,551,s.fmt(q.m.delay)+" фс",17,s.SUN,true,1.)
    if q.m.result.internal_eV!=null:s.label(999,586,"Энергия связи  "+s.fmt(-q.m.result.internal_eV,4)+" эВ",17,s.PALE)
    else:s.label(999,586,"Энергия связи  —",17,s.DIM)
    s.label(999,621,s.feedback,16,s.feedback_color,true,0.,375.)
    s.button(Rect2(981,670,187,40),"В лабораторию","transfer","Открыть эту запись в свободном режиме.",false,s.ICE,16)
    s.button(Rect2(1178,670,214,40),"Следующая" if s.success else "Заново","level."+str((s.level+1)%3) if s.success else "reset","Начать со стартового удара.",s.success,s.SEA,16)
    s.label(981,748,"Решено   "+str(s.wins.count(true))+" / 3",16,s.PALE,true)
    s.label(1392,748,"Попыток   "+str(s.attempt),16,s.PALE,false,1.)

func draw(s,q):
    view(s,q)
    plot(s,q)
    s.box(Rect2(958,80,458,696),s.PAPER,12,s.BORDER)
    if s.section==1:game(s,q)
    else:lab(s,q)
