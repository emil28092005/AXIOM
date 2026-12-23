extends SceneTree
const Probe = preload("res://probe.gd")
func _initialize():
    var m = Probe.new()
    if not m.load_file("res://crystal.axq"):
        push_error(m.failure)
        quit(1)
        return
    var original: PackedByteArray = m.crystal.checkpoint()
    if original != m.original or abs(m.state.bragg-.6316216)>.00001 or m.state.protons.size()!=64:
        push_error("Unexpected sample")
        quit(2)
        return
    if m.import_sample(original.slice(2)) or m.crystal.checkpoint()!=original:
        push_error("Bad AXQ load changed the sample")
        quit(3)
        return
    m.reset()
    for i in 3:
        if m.channel!=i or m.best < .1 or m.signal_now >= m.best:
            push_error("Missing scattering peak")
            quit(4)
            return
        print("Channel ", i+1, " peak ",m.best," at ",m.peak)
        m.aim_at(m.peak)
        if abs(m.signal_now-m.best)>.00001 or (m.rotation()*m.direction()).distance_to(Vector3.BACK)>.00001:
            push_error("Angular map disagrees with direct measurement")
            quit(5)
            return
        for frame in 44:
            m.update(1./60.)
    if not m.complete or m.score.size()!=3 or m.crystal.checkpoint()!=original:
        push_error("Diffraction challenge")
        quit(6)
        return
    if not m.crystal.bath(60.) or not m.crystal.advance(400):
        quit(7)
        return
    var hot = m.crystal.data()
    print("Hot sample I111 ",hot.bragg,"    Q6 ",hot.q6)
    if hot.bragg>.25 or hot.protons!=m.state.protons:
        quit(8)
        return
    if m.save("user://reheated.axq")!=OK:
        quit(9)
        return
    var snapshot: PackedByteArray = m.crystal.checkpoint()
    if not m.load_file("user://reheated.axq") or m.crystal.checkpoint()!=snapshot:
        quit(10)
        return
    print("PASS AXQ -> diffraction -> heating -> AXQ")
    quit(0)
