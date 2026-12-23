extends SceneTree

var base:String
var desk

func _initialize():
    base=OS.get_environment("AXIOM_DESK_ROOT")
    call_deferred("_start")

func _start():
    var args=OS.get_cmdline_user_args()
    var script=load(base.path_join("desk/panel.gd"))
    if script==null:
        printerr("ERROR  desktop panel")
        quit(2)
        return
    desk=script.new()
    desk.base=base
    desk.testing=args.has("--verify")
    desk.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    root.title="AXIOM   /   Материя"
    root.add_child(desk)
    if desk.testing:
        if not desk.record:
            printerr("ERROR  desktop startup  ",desk.notice)
            quit(2)
            return
        var suite=load(base.path_join("desk/check.gd")).new()
        await suite.run(self,desk,args)
    else:
        var j=args.find("--open")
        if j>=0 and j+1<args.size():
            desk.open_file(args[j+1])
