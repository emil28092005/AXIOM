extends RefCounted

var records={}
var bounds={}
var chosen=5009
var branch="cool"
var page=0
var flights={}
var prepared={}
var variants={}
var qchoice=2
var tags=["width30","width35","base","width45","width48","dt1","dt4","time5","time15","tau40","tau80"]
var titles=["Пакет 0,30 Å","Пакет 0,35 Å","Основная серия","Пакет 0,45 Å","Пакет 0,48 Å","Шаг 1 фс","Шаг 0,25 фс","Отключение в 5 пс","Отключение в 15 пс","Затухание 40 фс","Затухание 80 фс"]
var change="width30"

func read(file):
    var stream=FileAccess.open(file,FileAccess.READ)
    if not stream:return []
    var header=stream.get_csv_line()
    var rows=[]
    while not stream.eof_reached():
        var row=stream.get_csv_line()
        if row.size()==1:continue
        if row.size()!=header.size():return []
        var d={}
        for i in header.size():d[header[i]]=row[i]
        rows.append(d)
    return rows

func initialize(base):
    for row in read(base.path_join("results/series.csv")):
        if row.source=="demo":continue
        var n=int(row.source)
        if not n in records:records[n]={}
        records[n][row.arm]=row
    for row in read(base.path_join("results/cert800.csv")):
        if row.file.begins_with("demo") or int(row.fs)!=30000:continue
        bounds[int(row.file.left(4))]=float(row.energy_upper_K)
    for row in read(base.path_join("results/paths.csv")):
        if row.source!="demo":prepared[int(row.source)]=row
    for row in read(base.path_join("results/rpmd.csv")):
        if row.source=="demo":continue
        var n=int(row.source)
        if not n in flights:flights[n]={}
        flights[n][int(row.dv_m_s)]=row
    for row in read(base.path_join("results/sensitivity.csv")):
        if row.source=="demo":continue
        var n=int(row.source)
        if not n in variants:variants[n]={}
        variants[n][row.tag]=row
    for n in range(5001,5013):
        if not n in prepared or not n in flights or not n in variants:return false
        for k in [0,500,1200]:
            if k not in flights[n]:return false
        for tag in tags:
            if tag not in variants[n]:return false
        if not n in records or not n in bounds:return false
        for key in ["cool","gas","slow","fast"]:
            if not key in records[n]:return false
    return true

func invoke(s,key:String):
    if key.begins_with("row"):
        chosen=int(key.substr(3))
    if key.begins_with("study"):page=int(key.right(1))
    if key.begins_with("qspeed"):qchoice=int(key.right(1))
    if key.begins_with("choose"):
        chosen=int(key.substr(6,4))
        change=key.substr(10)
    if key=="qopen":
        if s.select_quantum(qchoice,"",str(chosen)):
            s.invoke("cloud_last")
        return
    if key in ["regenerate","setupvariant"]:
        if s.trial.busy():
            s.notify("Дождитесь окончания собственного опыта.")
            return
        var path=s.base.get_base_dir().get_base_dir().path_join("ports/gallery/native/starts/"+str(chosen)+"-24")
        if not DirAccess.dir_exists_absolute(path):
            s.notify("Нужны исходные камеры из полного комплекта.")
            return
        if not s.load_input(path):return
        var d=option_record(chosen,change if key=="setupvariant" else "base")
        s.trial.settings=[roundi(float(d.width_A)*100),roundi(float(d.first_tau_fs)),800,roundi(float(d.release_fs)/1000.),20,s.trial.SUB.find(int(d.substeps))]
        s.trial.selected=-1
    if key.begins_with("branch"):branch=key.substr(6)
    s.queue_redraw()

func paint(s):
    for i in 3:
        s.button(Rect2(856+189*i,86,181,41),["Сборка","Пути и толчки","Условия"][i],"study"+str(i),["Проверить сборку без стенок","Открыть одну из 36 записей RPMD","Как меняется результат при смене одного параметра"][i],page==i,s.ICE,16)
    if page==1:qpaint(s);return
    if page==2:sensitivity(s);return
    s.label(30,119,"Удержится ли образец без охлаждения?",32,s.WHITE,true)
    s.label(31,157,"24 камеры на старт. После 10 пс отвод энергии выключен. Проверяем ещё 20 пс без стенок и внешнего давления.",18,s.PALE)
    var cool=0
    var ejected=0
    var control=0
    var retained=0
    for n in records:
        var d=records[n]
        cool+=int(d.cool.intact)
        ejected+=int(d.fast.ejected)
        control=maxi(control,int(d.gas.end55))
        retained+=int(d.slow.end55=="96")
    var metrics=[["Целый образец",str(cool)+" из 12","Отрицательная энергия, 96 вместе"],
                 ["Без охлаждения","≤ "+str(control)+" H₂","В самой крупной группе к 30 пс"],
                 ["Толчок 500 м/с",str(retained)+" из 12","В конце все 96 в одной группе"],
                 ["Толчок 1 200 м/с",str(ejected)+" из 12","Выбита только выбранная H₂"]]
    stats(s,metrics)
    s.box(Rect2(24,326,900,520),s.PAPER,12,s.BORDER)
    var cols=[80,194,327,467,603,729,846]
    var labels=["Старт","Энергия, K","Граница, K","Rg, Å","Газ","500 м/с","1 200 м/с"]
    for i in cols.size():
        s.label(cols[i],361,labels[i],16,s.PALE,true,.5)
    for i in 12:
        var n=5001+i
        var a=records[n]
        var y=373+i*38
        var rect=Rect2(32,y,883,37)
        if n==chosen:s.box(rect,Color(s.SEA,.13),6,Color(s.SEA,.32))
        elif rect.has_point(s.cursor):s.box(rect,s.LIGHT,5)
        elif i%2==1:s.box(rect,Color(s.LIGHT,.46),5)
        var row=[n,s.fmt(float(a.cool.E30_K)),s.fmt(ceilf(bounds[n]*100.)/100.),s.fmt(float(a.cool.R30_A)),a.gas.end55,a.slow.end55,a.fast.end55]
        for j in cols.size():
            var tint=s.SEA if j==1 else (s.SUN if j==6 else (s.ICE if j==2 else s.WHITE))
            s.label(cols[j],y+25,str(row[j]),17,tint,j==0 or j==1,.5)
        s.area(rect,"row"+str(n),"Выбрать старт и посмотреть проверку")
    var selected=records[chosen]
    s.box(Rect2(941,326,475,520),s.PAPER,12,s.BORDER)
    s.label(965,366,"Старт  "+str(chosen),23,s.WHITE,true)
    s.label(1392,365,"30 пс",17,s.SEA,true,1.)
    s.label(965,403,"Энергия на молекулу, включая локализацию.",16,s.PALE)
    s.label(965,429,"Верхнюю границу независимо вычисляет",16,s.PALE)
    s.label(965,455,"Python по исходной формуле потенциала.",16,s.PALE)
    s.label(965,493,"Ниже — крупнейшая группа и расстояние",16,s.DIM)
    s.label(965,519,"от H₂ № %s до ближайшей молекулы."%selected.cool.target,16,s.DIM)
    var x=965
    for k in ["cool","gas","slow","fast"]:
        var tag={"cool":"Сборка","gas":"Газ","slow":"500","fast":"1200"}[k]
        s.button(Rect2(x,542,100,35),tag,"branch"+k,"Выбрать вариант опыта",k==branch)
        x+=109
    var d=selected[branch]
    for j in 3:
        s.label(965,615+j*33,["Крупнейшая группа","До соседа","Энергия на H₂"][j],16,s.PALE)
        s.label(1392,615+j*33,[d.end55+" / 96",s.fmt(float(d.nearest30_A))+" Å",s.fmt(float(d.E30_K))+" K"][j],18,s.WHITE,true,1.)
    s.label(965,725,"Расстояния в Å. Порог соседства 5,5 Å.",15,s.DIM)
    s.label(965,749,"Три правых столбца показывают размер группы.",15,s.DIM)
    s.button(Rect2(964,775,429,49),"Повторить с этими камерами","regenerate","Открыть настройки и заново рассчитать из исходных камер",false,s.SEA,16,true)

func option_record(n,tag):
    return variants[n][tag]

func stats(s,values):
    for i in values.size():
        var x=24+i*351
        s.box(Rect2(x,183,339,124),s.PAPER,11,s.BORDER)
        s.label(x+21,217,values[i][0],18,s.PALE,true)
        s.label(x+21,257,values[i][1],28,s.SEA if i!=3 else s.SUN,true)
        s.label(x+21,286,values[i][2],15,s.DIM,false,0.,307.)

func qpaint(s):
    s.label(30,119,"Удержание после подготовки при 4,2 K",31,s.WHITE,true)
    s.label(31,157,"Готовим пути из положений в 10 пс. Заново задаём скорости. В каждой тройке одинаковый старт, меняется только добавка скорости.",17,s.PALE)
    var counts=[0,0,0]
    var whole=0.
    for n in records:
        counts[0]+=int(flights[n][0].whole)
        counts[1]+=int(flights[n][500].whole)
        counts[2]+=int(flights[n][1200].escape)
        whole+=float(flights[n][0].whole_slices)
    stats(s,[["Без толчка",str(counts[0])+" из 12","96 центроидов вместе все 5 пс"],
            ["Толчок 500 м/с",str(counts[1])+" из 12","96 центроидов вместе все 5 пс"],
            ["Толчок 1 200 м/с",str(counts[2])+" из 12","Отделилась выбранная H₂"],
            ["На отдельных срезах",s.fmt(100.*whole/12.,1)+" %","Целая группа без удара, среднее"]])
    s.box(Rect2(24,326,900,520),s.PAPER,12,s.BORDER)
    var cols=[80,194,327,467,603,729,846]
    var labels=["Старт","E/N, K","Rg, Å","Цель","0 м/с","500 м/с","1 200 м/с"]
    for i in cols.size():
        s.label(cols[i],361,labels[i],16,s.PALE,true,.5)
    for i in 12:
        var n=5001+i
        var a=flights[n]
        var y=373+i*38
        var rect=Rect2(32,y,883,37)
        if n==chosen:s.box(rect,Color(s.SEA,.13),6,Color(s.SEA,.32))
        elif rect.has_point(s.cursor):s.box(rect,s.LIGHT,5)
        elif i%2==1:s.box(rect,Color(s.LIGHT,.46),5)
        var row=[n,s.fmt(float(prepared[n].E_K)),s.fmt(float(a[0].first_Rg_A)),"№ "+a[0].marker]
        for k in [0,500,1200]:row.append(s.fmt(float(a[k].nearest_A)))
        for j in cols.size():
            var tint=s.SEA if j==1 else (s.SUN if j==6 else (s.ICE if j==3 else s.WHITE))
            s.label(cols[j],y+25,str(row[j]),17,tint,j==0 or j==1,.5)
        s.area(rect,"row"+str(n),"Выбрать старт и открыть одну из трёх траекторий")
    var speed=[0,500,1200][qchoice]
    var d=flights[chosen][speed]
    s.box(Rect2(941,326,475,520),s.PAPER,12,s.BORDER)
    s.label(965,366,"Старт  "+str(chosen)+"    /    H₂ № "+d.marker,23,s.WHITE,true)
    s.label(1392,365,"5 пс",17,s.SEA,true,1.)
    s.label(965,403,"E/N — оценка при подготовке, в K на H₂.",16,s.PALE)
    s.label(965,429,"Rg — радиус инерции перед толчком.",16,s.PALE)
    s.label(965,455,"Справа три расстояния от цели до соседа",16,s.PALE)
    s.label(965,481,"в конце движения, в Å. Порог группы 5,5 Å.",16,s.PALE)
    for j in 3:
        s.button(Rect2(965+145*j,509,136,38),["Без удара","500 м/с","1 200 м/с"][j],"qspeed"+str(j),"Выбрать добавку скорости",j==qchoice)
    var row=[d.group+" / 96",s.fmt(float(d.final_slice_group)),s.fmt(float(d.work_meV),3)+" мэВ",s.fmt(float(d.nearest_A))+" Å"]
    for j in 4:
        s.label(965,590+j*34,["Группа центроидов","Средняя группа на срезе","Работа толчка","До соседа"][j],16,s.PALE)
        s.label(1392,590+j*34,row[j],18,s.SUN if j==3 else s.WHITE,true,1.)
    s.label(965,728,"При подготовке минимум — "+prepared[chosen].min_group+" из 96.",16,s.DIM)
    s.label(965,752,"Движение RPMD приближённое.",16,s.DIM)
    s.button(Rect2(964,775,429,49),"Открыть движение","qopen","Показать выбранный старт с его 128 срезами",false,s.SEA,16,true)

func sensitivity(s):
    s.label(30,119,"Влияние условий сборки",32,s.WHITE,true)
    s.label(31,157,"В каждом опыте изменяем один параметр, затем 20 пс следим за образцом без теплоотвода. Щёлкните по ячейке для повтора.",18,s.PALE)
    var cols=[98,184,274,362,450,538,626,714,802,890,978,1066,1154]
    var labels=["Старт","σ  0,30","σ  0,35","База","σ  0,45","σ  0,48","1 фс","¼ фс","5 пс","15 пс","τ  40","τ  80"]
    s.box(Rect2(24,191,1103,654),s.PAPER,12,s.BORDER)
    for i in labels.size():
        s.label(cols[i],233,labels[i],16,s.ICE if i==3 else s.PALE,true,.5)
    for i in 12:
        var n=5001+i
        var y=252+42*i
        s.label(cols[0],y+26,n,17,s.WHITE,true,.5)
        for j in tags.size():
            var tag=tags[j]
            var d=option_record(n,tag)
            var rect=Rect2(cols[j+1]-41,y,82,38)
            var active=(n==chosen and tag==change)
            var positive=int(d.intact)==1
            var tint=s.SEA if positive else s.SUN
            s.box(rect,Color(tint,.21 if active or rect.has_point(s.cursor) else .07),6,s.WHITE if active else Color.TRANSPARENT)
            s.label(cols[j+1],y+26,s.fmt(float(d.E_end_K),1),17,tint,active,.5)
            s.area(rect,"choose"+str(n)+tag,"Старт "+str(n)+"   ·   "+titles[j]+"   ·   "+s.fmt(float(d.E_end_K),4)+" K")
    s.label(cols[0],796,"Целы",16,s.PALE,true,.5)
    for j in tags.size():
        var total=0
        for n in records:total+=int(variants[n][tags[j]].intact)
        s.label(cols[j+1],796,str(total)+"/12",17,s.SEA if total==12 else s.SUN,true,.5)
    s.box(Rect2(1141,191,275,654),s.PAPER,12,s.BORDER)
    var d=option_record(chosen,change)
    s.label(1161,233,"Старт  "+str(chosen),22,s.WHITE,true)
    s.label(1161,269,titles[tags.find(change)],16,s.ICE,true,0.,234.)
    var data=[s.fmt(float(d.width_A))+" Å",s.fmt(float(d.first_tau_fs),0)+" фс",s.fmt(float(d.release_fs)/1000.,0)+" пс",s.fmt(1./float(d.substeps),2)+" фс"]
    for j in 4:
        s.label(1162,318+34*j,["Ширина σ","Сначала τ","Отключение","Шаг"][j],15,s.DIM)
        s.label(1393,318+34*j,data[j],17,s.WHITE,true,1.)
    s.draw_line(Vector2(1161,446),Vector2(1395,446),s.BORDER)
    s.label(1161,489,s.fmt(float(d.E_end_K),3)+" K",25,s.SEA if d.intact=="1" else s.SUN,true)
    s.label(1161,520,"Энергия на одну H₂",16,s.PALE)
    s.label(1161,555,"Вместе всё время",15,s.DIM)
    s.label(1393,555,d.min_largest,17,s.WHITE,true,1.)
    var help=["Бирюзовый — энергия","отрицательна и все 96","в одной группе на всей","свободной части записи.","Цвет зависит от обоих","условий, до округления."]
    for j in help.size():
        s.label(1161,605+j*24,help[j],15,s.DIM)
    s.button(Rect2(1160,765,237,52),"Открыть настройки","setupvariant","Задать ровно эти настройки и те же камеры",false,s.SEA,15,true)
