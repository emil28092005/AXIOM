extends SceneTree

func _initialize():
    if not ClassDB.class_exists("AxiomMotion"):
        GDExtensionManager.load_extension("res://axiom.gdextension")
    if not ClassDB.class_exists("AxiomMotion"):
        quit(1)
        return
    var m=ClassDB.instantiate("AxiomMotion")
    var n=ClassDB.instantiate("AxiomMotion")
    var q=ClassDB.instantiate("AxiomCrystal")
    var src:=FileAccess.get_file_as_bytes("res://connected.axq")
    if not m.launch(src) or not q.restore(src):
        quit(2)
        return
    var a=m.data()
    var start=m.checkpoint()
    if start.size()!=2100 or a.positions!=q.data().positions or a.protons!=q.data().protons or not is_equal_approx(a.temperature,4.2):
        quit(3)
        return
    if m.restore(start.slice(0,2000)) or m.launch(start) or m.resize(9.) or m.kick(0,Vector3.ZERO) or m.advance(-1,.25,0,0):
        quit(4)
        return
    if start!=m.checkpoint() or not n.restore(start):
        quit(5)
        return
    if not m.kick(3,Vector3(.0125,0,0)) or not m.advance(480,.25,0,0) or not n.advance(480,.25,0,0):
        quit(6)
        return
    var b=m.data()
    if b.positions==n.data().positions or b.time!=120. or b.heat!=0 or absf(b.balance-a.balance)>.00001 or b.positions.size()!=32 or b.protons!=a.protons:
        quit(7)
        return
    if not q.restore(m.project(16,60.,31)) or q.data().positions!=b.positions or q.data().electrons!=b.electrons:
        quit(8)
        return
    var saved=m.checkpoint()
    if not m.resize(14.) or not m.advance(24,.25,180,60) or m.data().heat==0 or not m.project(16,60.,1).is_empty():
        quit(9)
        return
    if not n.restore(saved) or n.data().positions!=b.positions or not m.prepare(src,25.,1234) or not is_equal_approx(m.data().temperature,25.):
        quit(10)
        return
    print("AxiomMotion launch, independent trajectories, invalid input, AXK restart, AXQ projection and heat passed")
    print("120 fs, residual ",b.balance-a.balance," eV")
    quit(0)
