extends RefCounted

# Optional acceleration for the viewer, also reusable without any scene.
# Coordinates are angstrom, times fs, masses u, and energies eV.
const AMU=103.64269652680505
const MASS={"H":1.00782503223,"D":2.01410177812}
const CUT=6.5
var core
var basis=""

func _init():
    if not ClassDB.class_exists("AxiomTriad") and OS.get_name()=="Linux":
        if FileAccess.file_exists("res://native/libaxiom_triad_gd.so") and FileAccess.file_exists("res://native/libaxiom_triad.so"):
            GDExtensionManager.load_extension("res://native/triad.gdextension")
    if ClassDB.class_exists("AxiomTriad"):core=ClassDB.instantiate("AxiomTriad")

func prepare(path):
    if core==null:return false
    if path==basis and path!="":return true
    basis=""
    var f=FileAccess.open(path,FileAccess.READ)
    if not f or f.get_length()!=85069*8:return false
    if not core.set_surface(f.get_buffer(f.get_length())):return false
    basis=path
    return true

func initial(atoms:String,energy:float,delay:float,distance:=7.)->PackedFloat64Array:
    if atoms.length() not in [2,3] or not (energy>=.025 and energy<=2.5 and absf(delay)<=160. and distance>=6.5 and distance<=40.):return PackedFloat64Array()
    var m=PackedFloat64Array([0.,0.,0.])
    for i in atoms.length():
        if not MASS.has(atoms[i]):return PackedFloat64Array()
        m[i]=MASS[atoms[i]]
    var u=sqrt(2.*energy/(AMU*m[0]))
    var v=sqrt(2.*energy/(AMU*m[2])) if m[2]>0. else 0.
    var t=maxf(distance/u,distance/v if m[2]>0. else 0.)
    var left=maxf(u*(t+maxf(-delay,0.)),distance)
    var right=maxf(v*(t+maxf(delay,0.)),distance)
    return PackedFloat64Array([m[0],m[1],m[2],-left,0.,right,u,0.,-v,.005,20.])

func steps(state:PackedFloat64Array,count:=1)->PackedFloat64Array:
    if core==null or basis=="":return PackedFloat64Array()
    return core.steps(state,count)

func outcome(row):
    if row.size()!=20:return ""
    var two=row[2]==0.
    var free=true
    for j in (1 if two else 2):
        var a=row[j]
        var b=row[j+1]
        var delta=row[j+7]-row[j+6]
        var internal=row[16+j]+.5*AMU*a*b/(a+b)*delta*delta
        if internal<0.:
            if two:return "12"
            var k=2 if j==0 else 0
            var sign_step=1. if j==0 else -1.
            var x=(a*row[3+j]+b*row[4+j])/(a+b)
            var v=(a*row[6+j]+b*row[7+j])/(a+b)
            if sign_step*(row[k+3]-x)>CUT*(1.+(a if j==0 else b)/(a+b)) and sign_step*(row[k+6]-v)>0.:
                return "12" if j==0 else "23"
        if row[4+j]-row[3+j]<CUT or delta<0.:free=false
    return "free" if free else "pending"

func forecast(path,atoms,energy,delay,time):
    if not prepare(path):return ""
    var state=initial(atoms,energy,delay)
    if state.is_empty():return ""
    state[10]=time*200
    return outcome(steps(state))
