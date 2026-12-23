extends SceneTree

# The game must ingest each real AXV and localise the same test disks as
# the independent Python client, without seeing their estimated positions.
func _initialize():
    var args := OS.get_cmdline_user_args()
    var script = load("res://echo.gd")
    if args.is_empty() or not script or not script.can_instantiate():
        quit(1)
        return
    var checks := 0
    var worst := 0.0
    var delta := 0.0
    for folder in ["free","mix","hex","cube","shift-90","shift-150","pair/Hydrogen96","pair/Field24"]:
        var dir := args[0].path_join(folder)
        var m = script.new()
        if not m.load_data(dir.path_join("medium.axv")):
            push_error(m.failure)
            quit(2)
            return
        var sample = JSON.parse_string(FileAccess.get_file_as_string(dir.path_join("summary.json")))
        if sample == null or m.states.size()!=1 or absf(m.medium.speed-sample.compression_m_s)>1.e-6:
            push_error("AXV mismatch in "+folder)
            quit(3)
            return
        var locations := FileAccess.open(dir.path_join("echo/locations.csv"), FileAccess.READ)
        if not locations or locations.get_csv_line().size()!=9:
            quit(4)
            return
        for row in (9 if args.has("--all") else 1):
            var target := locations.get_csv_line()
            if target.size()!=9:
                quit(5)
                return
            m.hidden = Vector2(target[1].to_float(),target[2].to_float())
            if not m.clear():
                quit(6)
                return
            for j in 3:
                if not m.shoot(j):
                    quit(7)
                    return
                while m.listening:
                    if not m.advance(21):
                        push_error(m.failure)
                        quit(8)
                        return
                if m.traces[j].size()!=m.SAMPLES:
                    quit(9)
                    return
            var ref := Vector2(target[6].to_float(),target[7].to_float())
            delta=maxf(delta,m.estimate.distance_to(ref)*m.DX)
            worst=maxf(worst,m.estimate.distance_to(m.hidden)*m.DX)
            if delta>.001 or worst>.2 or not m.mark(m.estimate) or not m.revealed:
                push_error("Echo disagreement in %s, trial %d. Error %g, delta %g" % [folder,row,worst,delta])
                quit(10)
                return
            checks+=1
        print(folder,"   ",m.medium.speed," m/s")
    print("Echo locations ",checks,"   worst error ",worst," mm   max difference from Python ",delta," mm")
    quit(0)
