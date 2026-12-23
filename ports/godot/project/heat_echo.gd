extends SceneTree
# Exercise the exact media sent by the pressure instrument.
var desk
var dest:=""
var failures:=0

func _initialize():
    call_deferred("_test")

func need(ok,note:String):
    if not ok:
        printerr("ERROR  ",note)
        failures+=1

func grab(name:String):
    if not dest:return
    var image
    for _i in 6:await RenderingServer.frame_post_draw
    image=root.get_texture().get_image()
    need(image.save_png(dest.path_join(name+".png"))==OK,"Image")

func _test():
    var args=OS.get_cmdline_user_args()
    var i=args.find("--shots")
    if i>=0:dest=args[i+1]
    var first=args.find("--input")
    var file="res://heat.axv" if first<0 else args[first+1]
    var scene=load("res://echo_scene.gd")
    if not scene or not scene.can_instantiate():
        quit(2)
        return
    desk=scene.new()
    desk.input_file=file
    root.add_child(desk)
    await process_frame
    var board=desk.panel
    var m=desk.m
    if m.states.is_empty():
        printerr("ERROR  ",m.failure)
        quit(2)
        return
    var times=[]
    if first<0:need(m.states.size()==4,"Four acoustic media")
    for j in m.states.size():
        desk._press(board.PICKS[j].get_center())
        need(m.index==j,"Select medium")
        var d=m.medium
        if first<0:
            need(absf(d.speed-[949.76,1094.06,1010.15,1210.38][j])<.01 and d.T==16.,"Medium coefficients")
            need(d.role==["A","B","EOS_T","EOS_S"][j],"Role")
            if j<2:
                need(d.beads==128 and d.observations==240 and d.origin.length()==8,"Recorded run")
            else:
                need(d.beads==0 and d.origin=="","EOS identity")
        for a in 3:
            need(m.shoot(a),"Launch probe")
            while m.listening:
                if not m.advance(16):
                    printerr("ERROR  ",m.failure)
                    quit(3)
                    return
            need(m.traces[a].size()==m.SAMPLES,"Time series")
        var error_mm=m.hidden.distance_to(m.estimate)*m.DX
        need(error_mm<.2,"Location error")
        var output="user://trial-"+str(j)+".csv" if not dest else dest.path_join("echo-"+str(j)+".csv")
        need(m.export_csv(output)==OK,"Save pressure traces")
        var input=FileAccess.open(output,FileAccess.READ)
        if input:
            var columns=input.get_csv_line()
            var line=input.get_csv_line()
            need(columns.size()==12 and line[7]==d.role and float(line[8])==d.T and line[11]==d.origin,"CSV provenance")
            input.close()
        times.append(m.peaks[0])
        print("Medium ",d.role,"   c ",d.speed," m/s   t_A ",m.peaks[0]," us   centre error ",error_mm," mm")
        if dest:
            desk._image()
            await grab("solve-"+str(j))
        need(m.mark(m.estimate) and m.revealed,"Reveal disk")
        if dest:
            need(m.advance(roundi(144./(d.speed*m.dt_us/(1000.*m.DX)))),"Reveal wave")
            desk._image()
            await grab("pulse-"+str(j))
    if first<0:
        desk._press(board.SWITCH.get_center())
        need(desk.m.medium.T==4.2 and desk.m!=m,"Switch to 4.2 K")
        desk._press(board.SWITCH.get_center())
        need(desk.m==m and desk.m.index==3 and desk.m.revealed,"Restore exact state")
        need(times[0]>times[2] and times[2]>times[1] and times[1]>times[3],"Transit times")
        var content=FileAccess.get_file_as_string(file)
        for tag in [",A,",",EOS_T,",",EOS_S,"]:
            var path="user://wrong-medium.axv"
            var fd=FileAccess.open(path,FileAccess.WRITE)
            fd.store_string(content.replace(tag,",OTHER,"))
            fd.close()
            need(not m.load_data(path),"Reject unknown material role")
    if failures==0:print("Measured media, both EOS controls, three sensors, material metadata and ranging OK")
    quit(int(failures>0))
