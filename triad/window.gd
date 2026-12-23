extends SceneTree

var screen

func _initialize():
    call_deferred("_start")

func _start():
    var args=OS.get_cmdline_user_args()
    var base=OS.get_environment("AXIOM_TRIAD_HOME")
    var script=load(base.path_join("panel.gd"))
    if script==null:
        printerr("ERROR  triad panel")
        quit(2)
        return
    screen=script.new()
    screen.base=base
    screen.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    root.title="AXIOM   /   Третий атом"
    root.add_child(screen)
    if screen.fatal!="":
        printerr("ERROR  ",screen.fatal)
        if screen.checking:
            quit(2)
        return
    if screen.checking:
        var suite=load(base.path_join("check.gd")).new()
        await suite.run(self,screen,args)
