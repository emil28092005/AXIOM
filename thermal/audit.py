"""Cross-check a frozen AXIOM result without importing its numerical kernel."""
from math import cos, exp, fsum, hypot, isclose, pi, remainder, sin
import csv
import struct
from run import N, binary, check

LAMBDA = 12.03302473882789
POSE = struct.Struct('<I' + '3f' * (2*N))


def near(a, b, label, tol=1e-8):
    check(isclose(a, float(b), rel_tol=0, abs_tol=tol), f'{label}: {a} versus {b}')


def squared(d):
    return sum(x*x for x in d)


def intensity_z(coords, length):
    angles = [12*pi*p[2]/length for p in coords]
    return (fsum(map(cos,angles))**2 + fsum(map(sin,angles))**2)/N**2


def sg(x):
    # Evaluate the analytic potential directly, without reading the table
    # or the production cubic coefficients. Distances are in angstroms.
    a = x/.529177210544
    return 315775.0248 * (exp(1.713-1.5671*a-.00993*a*a)
        -(12.14/a**6 + 215.2/a**8 + 4813.9/a**10 - 143.1/a**9) * exp(-max(0.,8.248/a-1)**2))


def directional(positions, centers, box, temperature):
    # Centered finite difference of potential along dilations of the
    # internal paths. Do not use any of the production force routines.
    X,Y,Z = box
    shift = sg(10.)
    step = 2.e-6
    factor = 1/(len(positions)*N)
    base = plus = minus = 0.
    for row in positions:
        for i,(x,y,z) in enumerate(row):
            a,b,c = centers[i]
            for j in range(i):
                xx,yy,zz = row[j]
                u,v,w = centers[j]
                dx,dy,dz = x-xx,y-yy,z-zz
                sx,sy,sz = (dx-a+u)*step, (dy-b+v)*step, (dz-c+w)*step
                nx,ny,nz = remainder(dx,X),remainder(dy,Y),remainder(dz,Z)
                for rx in (nx,nx-X if nx>=0 else nx+X):
                    if abs(rx)>10.001:
                        continue
                    for ry in (ny,ny-Y if ny>=0 else ny+Y):
                        if rx*rx+ry*ry>100.025:
                            continue
                        for rz in (nz,nz-Z if nz>=0 else nz+Z):
                            radius = hypot(rx,ry,rz)
                            if radius>10.001:
                                continue
                            check(radius>1.5,'Hard overlap in paths')
                            base += sg(min(10.,radius))-shift
                            plus += sg(min(10.,hypot(rx+sx,ry+sy,rz+sz)))-shift
                            minus += sg(min(10.,hypot(rx-sx,ry-sy,rz-sz)))-shift
    # Fixed-volume mean-field tail does not contribute to the derivative.
    width = 30./4096
    tail = 1000*shift/3 + width*fsum(r*r*sg(r) for r in
                                  (10+(i+.5)*width for i in range(4096)))
    tail -= 315775.0248 * 12.14 * .529177210544**6 / (3*40**3)
    return 1.5*temperature + (plus-minus)*factor/(4*step), base*factor + 2*pi*tail*N/(X*Y*Z)


def common_displacement(directory, job):
    """Mean squared translation of the sampled first plane relative to
    the molecular centroids. This is diagnostic only. It never changes an
    acceptance decision or the primary reported comparison.
    """
    _,frames = binary(directory/'frames.axtv',job,False)
    def displacement(row):
        return fsum((fsum(row[3*N+d::3])-fsum(row[d:3*N:3]))**2 for d in range(3))/N**2
    measured = []
    for step,*coords in POSE.iter_unpack(frames):
        if step>job.warm:
            measured.append(displacement(coords))
    check(len(measured)==job.sweeps//10, 'Missing COM frames')
    return fsum(measured)/len(measured), LAMBDA*(1-1/job.P**2)/(2*N*job.T_K)


def audit(directory, job, energy=False, full=True):
    box, paths = binary(directory/'last.axt',job,True)
    dimensions, frames = binary(directory/'frames.axtv',job,False)
    check(dimensions == box, 'Box mismatch')
    with (directory/'run.csv').open() as stream:
        table = list(csv.DictReader(stream))
    check(len(frames) == len(table)*POSE.size,'Frame count')
    for index in (range(len(table)) if full else (0,len(table)-1)):
        line = table[index]
        step,*points = POSE.unpack_from(frames,index*POSE.size)
        check(step == index*10 == int(line['sweep']), 'Step order')
        check(all(abs(x)<100 for x in points), 'Unphysical pose')
        c = list(zip(points[::3],points[1::3],points[2::3]))
        near(intensity_z(c[:N],box[2]),line['I006_centroids'],'Frame peak',1e-6)
    points = list(struct.iter_unpack('<3d',paths))
    check(all(abs(v)<100 for p in points for v in p), 'Unphysical path')
    beads = [points[k*N:(k+1)*N] for k in range(job.P)]
    centers = [tuple(fsum(w)/job.P for w in zip(*ring)) for ring in zip(*beads)]
    for a,b in zip(c,centers+beads[0]):
        for x,y in zip(a,b):
            near(x,y,'Coordinate of final pose',2.e-6)
    total = fsum(squared(a-b for a,b in zip(p,centers[i])) for r in beads for i,p in enumerate(r))
    near(total/(job.P*N),line['gyration_A2'],'Quantum spread')
    links = fsum(squared(a-b for a,b in zip(p,q)) for r,s in zip(beads,beads[1:]+beads[:1])
                 for p,q in zip(r,s))
    derivative = 1.5*job.P*job.T_K-job.P*job.T_K**2*links/(4*LAMBDA*N)
    near(derivative,line['K_thermo_K'],'Primitive estimator',1.e-7)
    near(fsum(intensity_z(row,box[2]) for row in beads)/job.P,line['I006_slices'],'Path peak')
    if energy:
        k,u = directional(beads,centers,box,job.T_K)
        near(k,line['K_virial_K'],'Analytic potential derivative',2.e-3)
        near(u,line['U_K'],'Analytic pair energy',2.e-4)
        return abs(k-float(line['K_virial_K'])),abs(u-float(line['U_K']))
    return 0.,0.
