"""Independent tests of AXN frames and analytic virials, standard Python only."""
from math import cos,exp,fsum,isclose,pi,remainder,sin,sqrt
import struct
from run import N, RECORD, binary, check, validate

KELVIN=315775.0248
BOHR=.529177210544


def near(a,b,what,tol=1.e-8):
    check(isclose(a,b,abs_tol=tol,rel_tol=0),f'{what}: {a} versus {b}')


def sg(r):
    # Analytic energy and radial derivative in K and K/angstrom.
    x=r/BOHR
    rep=exp(1.713-1.5671*x-.00993*x*x)
    rep_g=rep*(-1.5671-.01986*x)
    a,b,c,d=12.14/x**6,215.2/x**8,-143.1/x**9,4813.9/x**10
    v=a+b+c+d
    g=-(6*a+8*b+9*c+10*d)/x
    y=max(0.,8.248/x-1.)
    f=exp(-y*y)
    return KELVIN*(rep-v*f),KELVIN/BOHR*(rep_g-f*(g+v*16.496*y/x**2))


def correction(n):
    width=30./4096
    tail=1000*sg(10.)[0]/3+width*fsum(r*r*sg(r)[0] for r in
                                  (10+(i+.5)*width for i in range(4096)))
    tail-=KELVIN*12.14*BOHR**6/(3*40**3)
    return 2*pi*tail*n


def virial(rows,centers,box,T):
    # Differentiate U analytically instead of making virtual moves.
    # For every periodic image d = centroid separation + internal offset.
    # Under isotropic dilation only the first term scales with the box.
    X,Y,Z=box
    shift=sg(10.)[0]
    energy=internal=stress=0.
    for row in rows:
        for i,(x,y,z) in enumerate(row):
            a,b,c=centers[i]
            for j in range(i):
                xx,yy,zz=row[j]
                u,v,w=centers[j]
                dx,dy,dz=x-xx,y-yy,z-zz
                sx,sy,sz=dx-a+u,dy-b+v,dz-c+w
                ox,oy,oz=remainder(dx,X),remainder(dy,Y),remainder(dz,Z)
                for rx in (ox,ox-X if ox>=0 else ox+X):
                    if abs(rx)>=10.:
                        continue
                    for ry in (oy,oy-Y if oy>=0 else oy+Y):
                        xy=rx*rx+ry*ry
                        if xy>=100.:
                            continue
                        for rz in (oz,oz-Z if oz>=0 else oz+Z):
                            radius=sqrt(xy+rz*rz)
                            if radius>=10.:
                                continue
                            check(radius>1.5,'Hard overlap in paths')
                            value,slope=sg(radius)
                            energy+=value-shift
                            term=slope*(rx*sx+ry*sy+rz*sz)/radius
                            internal+=term
                            stress+=radius*slope-term
    P=len(rows)
    V=X*Y*Z
    tail=correction(N/V)
    U=energy/(P*N)+tail
    K=1.5*T+internal/(2*P*N)
    p=13.80649*(N*(T+tail)-stress/(3*P))/V
    return U,K,p


def peak(z,L):
    phase=[12*pi*x/L for x in z]
    return (fsum(map(cos,phase))**2+fsum(map(sin,phase))**2)/N**2


def audit(directory,job,source,analytic=False):
    validate(directory,job,source)
    header,paths,frames=binary(directory/'isobar.axn',job,source)
    end=header[12:15]
    last=(0,0)
    for j,row in enumerate(RECORD.iter_unpack(frames)):
        i,acc,lim,fcc,hcp,x,y,z,U,K,g,I,S,p,*coords=row
        check(i==10*j and 0<=acc-last[0] and 0<=lim-last[1] and acc+lim-sum(last)<=(10 if i else 0)
              and 0<=fcc+hcp<=N and .018-1.e-12<=N/(x*y*z)<=.036+1.e-12,'Invalid frame counters')
        near(y/x,sqrt(.75),'Aspect ratio')
        near(z/x,sqrt(1.5),'Aspect ratio')
        check(all(abs(t)<100 for t in coords),'Non-finite centroid')
        near(peak(coords[2::3],z),I,'Centroid intensity',1.e-6)
        last=(acc,lim)
    check(last==header[-2:],'Final volume counters')
    flat=list(struct.iter_unpack('<3d',paths))
    check(all(abs(x)<100 for point in flat for x in point),'Invalid bead')
    rows=[flat[k*N:(k+1)*N] for k in range(job.P)]
    centers=[tuple(fsum(v)/job.P for v in zip(*ring)) for ring in zip(*rows)]
    for a,b in zip(coords,(v for center in centers for v in center)):
        near(a,b,'Final centroid',2.e-6)
    rg2=fsum((a-b)**2 for row in rows for site,center in zip(row,centers)
             for a,b in zip(site,center))/(job.P*N)
    near(rg2,g,'Path spread')
    near(fsum(peak((c[2] for c in r),z) for r in rows)/job.P,S,'Slice intensity')
    if not analytic:
        return None
    potential,kinetic,pressure=virial(rows,centers,end,job.T_K)
    near(potential,U,'Potential',2.e-4)
    near(kinetic,K,'Kinetic',2.e-3)
    # A virtual cell shift can cross the derivative discontinuity at
    # the 10 A cutoff. The symmetric difference averages it over 4e-6.
    near(pressure,p,'Virial pressure',2.e-4)
    return abs(potential-U),abs(kinetic-K),abs(pressure-p)
