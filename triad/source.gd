extends RefCounted

func action(s,key,i):
    match key:
        "light":
            var path=s.new_name("Из света",".ax3")
            var file=FileAccess.open(path,FileAccess.WRITE) if path!="" else null
            if not file:
                s.notify("Ошибка сохранения условий.")
                return
            file.store_buffer(s.lab.raw)
            file.close()
            s.saved=path
            if not s.checking and OS.create_process(OS.get_environment("AXIOM_THERMAL_OPEN"),["--light",path])<=0:
                s.notify("Не удалось открыть опыт «Из света».")
        "order":
            s.source_order=i
            s.source_hit=i-1
        "prepare":
            if s.lab.m.captures.is_empty() or s.lab.m.has("photons"):
                s.demo()
            else:
                var a=s.args_of(s.lab.m)
                var n=a.find("--seed")+1
                a[n]=str(int(s.lab.m.seed)%2147483646+1)
                var data=s.ask(a)
                if data.is_empty():return
                s.set_lab(data,0.)
            s.navigate(4)
            s.refs[0]=0.
            s.source_order=s.lab.m.atoms.length()
            s.source_hit=-1
        "enter":
            s.refs[0]=0.
            s.navigate(0)
            s.seek(0.)
            s.playing=true

func token(s,x,y,t,color,on):
    s.draw_circle(Vector2(x,y),29.,Color(color,.115 if on else .045))
    s.draw_arc(Vector2(x,y),29.,0.,TAU,55,Color(color,.91 if on else .3),1.6,true)
    s.label(x,y+6,t,18,color if on else s.DIM,true,.5,52.)

func arrow(s,x,y,end,color):
    s.draw_line(Vector2(x,y),Vector2(end-6,y),color,1.8,true)
    s.draw_colored_polygon(PackedVector2Array([Vector2(end,y),Vector2(end-10,y-5),Vector2(end-10,y+5)]),color)

func draw(s):
    var m=s.lab.m
    if m.has("photons"):
        photons(s,m)
        return
    var entries=m.captures
    var count=entries.size()
    var colors=[s.ICE,s.SEA,s.SUN]
    s.box(Rect2(24,80,882,571),s.PAPER,12,s.BORDER)
    s.label(49,127,"От зарядов к нейтральным атомам",25,s.WHITE,true)
    if count==0:
        s.label(49,211,"Для этой записи начальные атомы заданы напрямую.",20,s.ICE)
        s.label(49,254,"У дейтерия в ядре есть нейтрон. Модель захвата",18,s.PALE)
        s.label(49,285,"рассчитана только для протонов и электронов.",18,s.PALE)
        s.button(Rect2(49,372,440,48),"Приготовить три атома водорода","prepare.0","Вернуться к примеру с захватами.",false,s.SEA,17,true)
    else:
        s.label(49,164,"Время считается от первого состояния полностью ионизованного газа.",16,s.PALE)
        s.button(Rect2(715,101,166,35),"До захватов","order.0","Показать исходный состав.",s.source_order==0,s.SEA,15)
        var labels=["Время, с","Протон","Электрон","Атом","Фотон, эВ","Длина волны"]
        var x=[121,271,423,583,717,819]
        for j in x.size():s.label(x[j],213,labels[j],15,s.DIM,false,.5)
        for j in count:
            var y=276.+109.*j
            var ev=entries[j]
            var active=s.source_order>j
            var color=colors[j] if active else s.DIM
            var area=Rect2(48,y-43,834,88)
            var focus=area.has_point(s.cursor) or j==s.source_order-1
            s.box(area,s.LIGHT if focus else Color(s.BASE,.54),11,color if focus else s.BORDER)
            s.label(x[0],y+7,s.fmt(ev.seconds,3),19,color,true,.5)
            token(s,x[1],y,"p"+str(int(ev.proton)),s.SUN,active)
            token(s,x[2],y,"e"+str(int(ev.electron)),s.ICE,active)
            s.label(346,y+6,"+",20,s.PALE,false,.5)
            arrow(s,x[2]+46,y,x[3]-47,s.DIM)
            token(s,x[3],y,"H "+str(j+1),colors[j],active)
            s.label(658,y+6,"+",20,s.PALE,false,.5)
            s.label(x[4],y+7,s.fmt(ev.photon_eV,3) if active else "—",17,color,true,.5)
            s.label(x[5],y+7,s.fmt(ev.wavelength_nm,2)+" нм" if active else "—",16,s.PALE,false,.5)
            s.area(area,"order."+str(j+1),"Выбрать событие. Номера протона и электрона взяты из журнала захватов.")
        s.label(49,606,"Номер атома соответствует порядку его появления. В сцене GLB хранится запись захвата.",16,s.PALE,false,0.,833.)
    s.box(Rect2(922,80,494,571),s.PAPER,12,s.BORDER)
    s.label(948,127,"Состав",24,s.WHITE,true)
    s.label(1390,126,"Серия   "+str(int(m.seed)),16,s.DIM,false,1.,258.)
    var total=0.
    var incident=0.
    var n=mini(s.source_order,count)
    for i in n:
        total+=entries[i].photon_eV
        incident+=entries[i].kinetic_eV
    var rows=["Свободные протоны","Свободные электроны","Нейтральные атомы","Излучённые фотоны"]
    for i in 4:
        var y=183+42*i
        s.label(948,y,rows[i],17,s.PALE)
        var num=count-n if i<2 else n
        if not count and i==2:num=m.atoms.length()
        s.label(1390,y,str(num) if count or i==2 else "—",21,s.ICE if i<2 else s.SEA,true,1.)
    s.draw_line(Vector2(948,338),Vector2(1390,338),s.BORDER,1.)
    s.label(948,381,"Баланс излучения",20,s.WHITE,true)
    var numbers=[incident,13.5984346*n,total]
    for i in 3:
        var y=428.+42.*i
        s.label(948,y,["Энергия движения","Энергия связывания","Унесено фотонами"][i],17,s.PALE)
        s.label(1390,y,s.fmt(numbers[i],5)+" эВ" if count else "—",18,s.WHITE if i<2 else s.SUN,true,1.)
    s.button(Rect2(948,564,442,44),"Новая серия захватов" if count else "Вернуться к водороду","prepare.0","Другой случайный старт при тех же заданных условиях последующего столкновения.",false,s.ICE,16)
    s.box(Rect2(24,667,1392,183),s.PAPER,12,s.BORDER)
    s.label(49,711,"Подготовка к столкновению",21,s.SEA,true)
    s.label(49,749,"Из модели газа берём атомы. Координаты и скорости для столкновения задаём отдельно.",17,s.PALE,false,0.,944.)
    s.label(49,779,"В общем электронном состоянии перестаём различать отдельные электроны.",17,s.PALE)
    s.label(49,819,"Газ    10 000 K   ·   исходная концентрация 10¹¹ см⁻³" if count else "Изотопы в этой записи заданы в начальных условиях.",15,s.DIM)
    s.label(1216,730,m.atoms+"   ·   "+s.fmt(m.energy,3)+" эВ   ·   "+s.fmt(m.delay,2)+" фс",17,s.ICE,true,.5)
    var next="enter" if n==count else "order."+str(n+1)
    s.button(Rect2(1045,753,344,51),"Открыть столкновение" if count==n else "Следующий захват",next,"Перейти к подготовленному состоянию выбранных атомов.",false,s.SEA,17,true)

func photons(s,m):
    var colors=[s.ICE,s.SEA,s.SUN]
    s.box(Rect2(24,80,882,571),s.PAPER,12,s.BORDER)
    s.label(49,127,"Двенадцать фотонов",25,s.WHITE,true)
    s.label(883,126,"γ + γ    →    p + p̄     /     e⁻ + e⁺",19,s.ICE,true,1.)
    s.label(49,166,"Заданы точки рождения пар, углы рассеяния и направления излучения при захвате.",16,s.PALE,false,0.,834.)
    var x=[120,273,421,581,719,821]
    for j in x.size():s.label(x[j],215,["Канал","2γ, ГэВ","2γ, МэВ","Захват, эВ","Атом","Фотон, эВ"][j],15,s.DIM,false,.5)
    var energy=0.
    var radiation=0.
    for j in 3:
        var a=m.photons.cells[j]
        var r=m.captures[j]
        var y=277.+106.*j
        var w=float(a.proton.g1[0])+float(a.proton.g2[0])
        var v=float(a.electron.g1[0])+float(a.electron.g2[0])
        energy+=w+v
        radiation+=r.photon_lab_eV
        s.box(Rect2(48,y-42,834,84),s.LIGHT,11,s.BORDER)
        s.label(x[0],y+7,"№ "+str(j+1),19,colors[j],true,.5)
        s.label(x[1],y+7,s.fmt(w*1.e-9,5),18,s.SUN,true,.5)
        s.label(x[2],y+7,s.fmt(v*1.e-6,5),18,s.ICE,true,.5)
        s.label(x[3],y+7,s.fmt(r.kinetic_eV,4),18,s.PALE,true,.5)
        token(s,x[4],y,"H "+str(j+1),colors[j],true)
        s.label(x[5],y+7,s.fmt(r.photon_lab_eV,5),16,s.WHITE,true,.5)
    s.label(49,579,"Захват — энергия относительного движения протона и электрона в системе центра масс.",16,s.PALE,false,0.,833.)
    s.label(49,612,"Энергии фотонов даны в лабораторной системе. Показано излучение трёх атомов H.",16,s.PALE,false,0.,833.)
    s.box(Rect2(922,80,494,571),s.PAPER,12,s.BORDER)
    s.label(948,127,"Две ветви",24,s.WHITE,true)
    s.label(1390,126,s.fmt(energy*1.e-9,6)+" ГэВ",19,s.SUN,true,1.)
    var rows=["Протоны и антипротоны","Электроны и позитроны","После захвата","Излучено при захватах","Суммарный заряд","Барионное число","Лептонное число"]
    var values=["3  +  3","3  +  3","3 H  +  3 анти-H","6 γ","0","0","0"]
    for i in 7:
        var y=189+43*i
        s.label(948,y,rows[i],17,s.PALE)
        s.label(1390,y,values[i],19,s.ICE if i<2 else s.SEA,true,1.)
    s.draw_line(Vector2(948,475),Vector2(1390,475),s.BORDER,1.)
    s.label(948,516,"Только излучение H",17,s.PALE)
    s.label(1390,516,s.fmt(radiation,6)+" эВ",18,s.SUN,true,1.)
    s.button(Rect2(948,564,442,44),"Открыть «Из света»","light","Сохранить эту запись и повторить опыт из 12 фотонов.",false,s.ICE,16)
    s.box(Rect2(24,667,1392,183),s.PAPER,12,s.BORDER)
    s.label(49,711,"Передача трёх атомов",21,s.SEA,true)
    s.label(49,749,"Положения и скорости рассчитаны из траекторий частиц. Антиводород разлетается отдельно.",17,s.PALE,false,0.,960.)
    s.label(49,779,"После захватов H летят свободно "+s.fmt(float(m.photons.coast_fs),1)+" фс в сопутствующей системе.",17,s.PALE)
    s.label(49,819,"Условный опыт. Частота таких событий и вероятность всей цепочки не вычисляются.",15,s.DIM)
    s.label(1216,730,m.atoms+"   ·   "+s.fmt(m.energy,3)+" эВ   ·   "+s.fmt(m.delay,3)+" фс",17,s.ICE,true,.5)
    s.button(Rect2(1045,753,344,51),"Открыть столкновение","enter","Перейти к рассчитанному движению трёх ядер.",false,s.SEA,17,true)
