"""Independent read-back of AXL, event ledger, CSV and AX3. Stdlib only.

No project imports and no dependence on the forward solver. This checks
kinematic consistency and the interface, not reaction probabilities.
"""
from argparse import ArgumentParser
from decimal import Decimal as D, localcontext
import csv
import json
from pathlib import Path
import struct
import sys
import zlib

MP=D('938272089.43')
ME=D('510998.95069')
B=D('13.598434599702')
MH=MP+ME-B
C=D('2997.92458')
MASS={'g':D(0),'e-':ME,'e+':ME,'p':MP,'pbar':MP,'H':MH,'Hbar':MH}
QN={'g':(0,0,0),'p':(1,1,0),'pbar':(-1,-1,0),'e-':(-1,0,1),
    'e+':(1,0,-1),'H':(0,1,1),'Hbar':(0,-1,-1)}
KEYS=('p','e-','H','Hbar')
IN=(('g','g'),('g','g'),('p','e-'),('pbar','e+'))
OUT=(('p','pbar'),('e-','e+'),('H','g'),('Hbar','g'))
HEADER=struct.Struct('<8sII')
ROW=struct.Struct('<20d')
ZERO=(D(0),)*3


def require(ok,why):
    if not ok:raise ValueError(why)


def vec(row):
    return tuple(map(D,row))


def plus(a,b):
    return tuple(x+y for x,y in zip(a,b,strict=True))


def minus(a,b):
    return tuple(x-y for x,y in zip(a,b,strict=True))


def scale(a,t):
    return tuple(t*x for x in a)


def dot(a,b):
    return sum(x*y for x,y in zip(a,b,strict=True))


def sp(a,b):
    return a[0]*b[0]-dot(a[1:],b[1:])


def norm(a):
    return dot(a,a).sqrt()


def normalized(a):
    return scale(a,1/norm(a))


def cross(a,b):
    x,y,z=a
    p,q,r=b
    return y*r-z*q,z*p-x*r,x*q-y*p


def lc_to_cm(v,system):
    # Use the two light-cone components along the net momentum.
    # Independent from the rotation-free matrix in the forward solver.
    p=norm(system[1:])
    if not p:return v
    n=normalized(system[1:])
    a=dot(n,v[1:])
    h=((system[0]+p)/(system[0]-p)).sqrt()
    f=(v[0]+a)/h
    b=(v[0]-a)*h
    return ((f+b)/2,*plus(v[1:],scale(n,(f-b)/2-a)))


def velocity(v):
    return scale(v[1:],C/v[0])


def load(folder):
    b=(folder/'incoming.axl').read_bytes()
    tag,length,crc=HEADER.unpack_from(b)
    require(tag==b'AXLI0001' and length==len(b)-16 and zlib.crc32(b[16:])==crc,'AXL checksum')
    source=json.loads(b[16:])
    require(source==json.loads((folder/'incoming.json').read_bytes()) and source['format']=='AXLI-1','Input mismatch')
    b=(folder/'shot.ax3').read_bytes()
    tag,length,count=HEADER.unpack_from(b)
    require(tag==b'AXTR0001' and len(b)==20+length+ROW.size*count and
            zlib.crc32(b[:-4])==int.from_bytes(b[-4:],'little'),'AX3 checksum')
    metadata=json.loads(b[16:16+length])
    require(metadata['photons']==source and metadata['direction']==1 and metadata['atoms']=='HHH','AX3 input')
    trajectory=list(ROW.iter_unpack(b[16+length:-4]))
    report=json.loads((folder/'events.json').read_bytes())
    require(report['format']=='AXLF-1' and report['basis']==metadata['basis'] and
            report['result']==metadata['result'],'Reports disagree')
    with (folder/'vertices.csv').open() as file:
        csv_rows=list(csv.reader(file))[1:]
    return source,report,trajectory,csv_rows


class Check:
    def __init__(self):
        self.peaks={}

    def same(self,a,b,unit,tolerance='1e-45'):
        err=norm(minus(a,b)) if isinstance(a,(list,tuple)) else abs(a-b)
        require(err<D(tolerance),f'{unit} discrepancy {err}')
        self.peaks[unit]=max(err,self.peaks.get(unit,0))

    def shell(self,v,m):
        require(len(v)==4 and v[0]>0,'Non-positive energy')
        self.same(v[0],(m*m+dot(v[1:],v[1:])).sqrt(),'on_shell_eV')

    def vertex(self,event,idx,j,rows):
        require(event['index']==idx and event['event']==KEYS[j] and
                tuple(event['inputs'])==IN[j] and tuple(event['outputs'])==OUT[j],'Vertex labels')
        ins,outs=[tuple(map(vec,event[k])) for k in ('incoming','outgoing')]
        require(len(ins)==len(outs)==2,'Vertex counts')
        for side,types,particles in [('in',IN[j],ins),('out',OUT[j],outs)]:
            for label,v in zip(types,particles,strict=True):
                self.shell(v,MASS[label])
                row=next(rows)
                require(row[:2]==[str(idx),KEYS[j]] and vec(row[2:6])==vec(event['at'])
                        and row[6:8]==[side,label] and vec(row[8:])==v,'CSV read-back')
            require(list(plus(*(QN[label] for label in types)))==event['quantum_numbers'],'Quantum numbers')
        self.same(plus(*ins),plus(*outs),'vertex_eV')
        return ins,outs

    def creation(self,event,source,ins,outs,j):
        require(vec(event['at'])==vec(source['at']) and ins==(vec(source['g1']),vec(source['g2'])),
                'Input photons differ')
        system=plus(*ins)
        w=sp(system,system).sqrt()
        require(w>2*(ME if j else MP),'Production below threshold')
        self.same(w,D(event['w_eV']),'pair_eV')
        axis=normalized(lc_to_cm(ins[0],system)[1:])
        observed=normalized(lc_to_cm(outs[0],system)[1:])
        self.same(dot(observed,axis),D(source['cosine']),'scattering_cosine')
        self.same(observed,vec(event['direction']),'scattered_direction')
        ref=(0,0,1) if abs(axis[2])<D('.85') else (1,0,0)
        u=normalized(cross(ref,axis))
        v=cross(axis,u)
        phi=normalized((dot(observed,u),dot(observed,v)))
        self.same(phi,vec(source['azimuth']),'azimuth')
        for outgoing in outs:
            self.same(lc_to_cm(outgoing,system)[0],w/2,'equal_energy_eV')
        if not j:
            require(D('2.15e9')<=w<D('2.95e9') and abs(dot(observed,axis))<D('.6'),'OPAL acceptance')

    def capture(self,event,source,ins,outs,j,origins,frame,coast):
        at=vec(event['at'])
        for body,origin in zip(ins,origins,strict=True):
            dt=at[0]-origin[0]
            require(dt>0,'Capture before production')
            self.same(plus(origin[1:],scale(velocity(body),dt)),at[1:],'flight_A')
        system=plus(*ins)
        mass=sp(system,system).sqrt()
        rel=mass-MP-ME
        self.same(rel,D(event['relative_eV']),'relative_eV')
        k=(B+rel)*(1-(B+rel)/(2*mass))
        photon=lc_to_cm(outs[1],system)
        self.same(k,photon[0],'capture_photon_eV')
        self.same(k,D(event['photon_cm_eV']),'photon_label_eV')
        self.same(outs[1][0],D(event['photon_lab_eV']),'laboratory_eV')
        recoil=lc_to_cm(outs[0],system)
        self.same(recoil[0]-MH,norm(recoil[1:])**2/(recoil[0]+MH),'recoil_eV')
        self.same(plus(recoil[1:],photon[1:]),ZERO,'recoil_momentum_eV')
        self.same(normalized(outs[1][1:]),vec(source['anti_axis' if j else 'photon_axis']),'emission')
        local=lc_to_cm(outs[0],frame)
        self.same(local,vec(event['local4']),'local_frame_eV')
        speed=velocity(local)
        self.same(speed[1:],ZERO[:2],'transverse_A_fs')
        x=at[1]+coast*speed[0]
        self.same(x,D(event['x_A']),'atomic_A')
        self.same(speed[0],D(event['v_A_fs']),'atomic_A_fs')
        return x,speed[0],local

    def check(self,folder):
        source,report,track,csv_rows=load(folder)
        rows=iter(csv_rows)
        events=report['events']
        balance=report['ledger']
        frame=vec(source['matter_frame'])
        self.shell(frame,D(1))
        require(frame[1:3]==(0,0) and frame[3]>0,'Frame axis')
        coast=D(source['coast_fs'])
        require(coast>=0,'Negative coast time')
        frames=(frame,(frame[0],*scale(frame[1:],-1)))
        require(len(csv_rows)==48 and len(events)==12 and len(source['cells'])==3,'Event counts')
        start=(D(0),)*4
        finish=start
        atomic=start
        rest=start
        products=[[],[]]
        previous=[None,None]
        for i,cell in enumerate(source['cells']):
            parents=[]
            launches=[]
            for j in range(4):
                e=events[4*i+j]
                ins,outs=self.vertex(e,i+1,j,rows)
                if j<2:
                    self.creation(e,cell[('proton','electron')[j]],ins,outs,j)
                    parents.append(outs)
                    launches.append(vec(e['at']))
                    start=plus(start,plus(*ins))
                else:
                    side=j-2
                    require(ins==tuple(r[side] for r in parents),'Track continuity')
                    x,v,local=self.capture(e,cell,ins,outs,side,launches,frames[side],coast)
                    here=vec(e['at'])
                    synced=(here[0],here[2],here[3])
                    if i:self.same(synced,previous[side],'synchronization')
                    previous[side]=synced
                    products[side].append((x,v))
                    finish=plus(finish,plus(*outs))
                    if side:rest=plus(rest,plus(*outs))
                    else:
                        rest=plus(rest,outs[1])
                        atomic=plus(atomic,local)
        self.same(start,finish,'history_eV')
        self.same(start,vec(balance['incoming']),'incoming_eV')
        self.same(finish,vec(balance['outgoing']),'outgoing_eV')
        self.same(atomic[0]-3*MH,D(balance['local_kinetic_eV']),'kinetic_eV')
        self.same(atomic[1:],ZERO,'atomic_momentum_eV')
        self.same(6*MH,D(balance['mass_energy_eV']),'rest_eV')
        require([balance[k] for k in ('photons_in','atoms','anti_atoms','photons_out')]==[12,3,3,6],
                'Species ledger')
        for j,name in enumerate(('matter','anti')):
            x,v=zip(*products[j])
            self.same(x,vec(balance[name+'_x_A']),'position_labels_A')
            self.same(v,vec(balance[name+'_v_A_fs']),'velocity_labels_A_fs')
            if j:
                require(all(x[p+1]-x[p]>D('6.5') and v[p+1]>v[p] for p in range(2)),'Anti branch')
            else:
                for k,n in enumerate((*x,*v)):
                    require(track[0][3+k]==(0. if abs(n)<D('1e-38') else float(n)),'Initial MD bit mismatch')
        masses=track[0][:3]
        require(masses==(1.00782503223,)*3,'Isotope masses')
        offset=vec(track[0][11:13])
        initial=sum(offset)
        self.same(initial+3*MH-atomic[0],D(balance['transfer_delta_eV']),'interface_eV')
        self.same(sum(vec(track[-1][11:13]))-initial,D(balance['classical_drift_eV']),'classical_drift_eV')
        # Independent equal-mass classification. Confirm that the unbound
        # spectator is already moving away beyond all pair configurations.
        f=track[-1]
        result=report['result']
        channel=result['outcome']
        if channel in ('12','23'):
            j=0 if channel=='12' else 1
            sign=1-2*j
            k=2-2*j
            x=.5*(f[3+j]+f[4+j])
            u=.5*(f[6+j]+f[7+j])
            require(sign*(f[3+k]-x)>9.75 and sign*(f[6+k]-u)>0,'Bound state not isolated')
            e=.25*masses[0]*103.64269652680505*(f[6+j]-f[7+j])**2+f[16+j]
            require(e<0 and abs(e-result['internal_eV'])<1.e-12,'Binding energy')
            matching=balance['kinematic_matching']
            single=vec(matching['H_lab'])
            mol=vec(matching['H2_lab'])
            self.shell(single,MH)
            self.shell(mol,2*MH+D(result['internal_eV']))
            self.same(start,plus(rest,plus(single,mol)),'matched_exit_eV')
        elif channel=='free':
            require(all(f[4+j]-f[3+j]>=6.5 and f[7+j]>=f[6+j] for j in range(2)),'Free state')
        else:require(channel=='pending','Unknown channel')
        return dict(photons=12,vertices=12,four_vectors=48,frames=len(track),basis=report['basis'],
                    channel=channel,entrance_binary64_exact=True,
                    peaks={k:float(v) for k,v in self.peaks.items()})


def audit(folder):
    with localcontext() as ctx:
        ctx.prec=88
        return Check().check(folder)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('--out',type=Path)
    args=parser.parse_args()
    try:
        result=audit(args.folder)
        if args.out:args.out.write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result,indent=2))
    except (ValueError,ArithmeticError,OSError,IndexError,KeyError,TypeError) as exc:
        sys.exit('AXIOM   '+str(exc))
