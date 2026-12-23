"""Special-relativistic event kinematics and the unpolarized two-photon channels.

Use c=1 in four-vectors, eV for all components, angstrom and fs for geometry.
The caller chooses a local decimal precision. No global context is modified.
"""
from dataclasses import dataclass
from decimal import Decimal as D, localcontext
from functools import wraps
from random import Random

PREC=72
MP=D('938272089.43')
ME=D('510998.95069')
BIND=D('13.598434599702')
MH=MP+ME-BIND
C=D('2997.92458')  # angstrom/fs
RE=D('2.8179403205e-15')
PI=D('3.141592653589793238462643383279502884197169399375105820974944592307816406')
HALF=D('.5')
EPS=D('1e-46')
ZERO=D(0)
ONE=D(1)
ORIGIN=(ZERO,ZERO,ZERO)
X=(ONE,ZERO,ZERO)
Z=(ZERO,ZERO,ONE)
MASS={'g':ZERO,'p':MP,'e-':ME,'pbar':MP,'e+':ME,'H':MH,'Hbar':MH}
# Electric charge in units of e, baryon number, lepton number.
NUMBERS={'g':(0,0,0),'p':(1,1,0),'pbar':(-1,-1,0),'e-':(-1,0,1),
         'e+':(1,0,-1),'H':(0,1,1),'Hbar':(0,-1,-1)}

# OPAL hep-ex/0209052, Tables 3 and 4. Integrated W bins, |cos theta*| < 0.6.
# Cross sections are nb. Separate normalized angular histograms below.
OPAL=tuple(tuple(D(t) for t in r.split()) for r in (
    "2.15 2.25 2.69 .39 .28","2.25 2.35 1.53 .27 .16",
    "2.35 2.45 1.39 .26 .14","2.45 2.55 .96 .22 .10",
    "2.55 2.75 .62 .22 .08","2.75 2.95 .19 .11 .02"))
BANDS=tuple(tuple(D(t) for t in r.split()) for r in (
    '4.91 4.62 2.61 2.24 1.40 .67','.80 .51 .23 .31 1.03 1.17'))


def precise(function):
    @wraps(function)
    def call(*args,**kw):
        with localcontext() as ctx:
            ctx.prec=PREC
            return function(*args,**kw)
    return call


def check(value,message):
    if not value:raise ValueError(message)


def number(x):
    check(isinstance(x,(str,int,D)) and not isinstance(x,bool) and len(str(x))<160,'Expected an exact number')
    v=D(x)
    check(v.is_finite() and (v==0 or -128<=v.adjusted()<=20),'Number out of range')
    return v


def vector(v):
    check(isinstance(v,(list,tuple)) and len(v)==3,'Three coordinates required')
    return tuple(map(number,v))


def add(a,b):
    return (a[0]+b[0],a[1]+b[1],a[2]+b[2])


def sub(a,b):
    return (a[0]-b[0],a[1]-b[1],a[2]-b[2])


def times(a,t):
    return (a[0]*t,a[1]*t,a[2]*t)


def dot(a,b):
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]


def cross(a,b):
    return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])


def norm(a):
    return dot(a,a).sqrt()


def unit(a):
    n=norm(a)
    check(n>0,'No direction for the zero vector')
    return times(a,1/n)


def trident(n):
    # Avoid the polar singularity in the azimuth basis.
    u=unit(cross(Z if abs(n[2])<D('.85') else X,n))
    return u,cross(n,u)


def cone(n,mu,azimuth):
    check(abs(mu)<=1 and len(azimuth)==2,'Invalid scattering angle')
    co,si=azimuth
    check(abs(co*co+si*si-1)<EPS,'Invalid azimuth')
    u,v=trident(n)
    return add(times(n,mu),times(add(times(u,co),times(v,si)),(1-mu*mu).sqrt()))


def phase(n,v):
    a,b=trident(n)
    x,y=dot(a,v),dot(b,v)
    r=(x*x+y*y).sqrt()
    return (x/r,y/r) if r else (ONE,ZERO)


@dataclass(frozen=True)
class Four:
    E:D
    p:tuple

    def __add__(self,other):return Four(self.E+other.E,add(self.p,other.p))
    def __sub__(self,other):return Four(self.E-other.E,sub(self.p,other.p))
    def flat(self):return (self.E,*self.p)
    def flip(self):return Four(self.E,times(self.p,-1))
    def squared(self):return self.E*self.E-dot(self.p,self.p)
    def mass(self):
        q=self.squared()
        check(q>0,'A timelike four-vector is required')
        return q.sqrt()
    def error(self):return max(map(abs,self.flat()))
    def speed(self):return times(self.p,C/self.E)
    def verify(self,m):
        check(0<self.E<D('1e10') and abs(self.squared()-m*m)<EPS,'Mass shell failed')
        return self

    @staticmethod
    def read(row,mass):
        check(isinstance(row,(tuple,list)) and len(row)==4,'Four components required')
        return Four(number(row[0]),vector(row[1:])).verify(mass)

    def boost(self,total):
        # Active rotation-free boost from the rest frame of total. Reverse
        # by using total.flip(). No division by the boost momentum.
        w=total.mass()
        product=dot(total.p,self.p)
        scale=(self.E+product/(total.E+w))/w
        return Four((total.E*self.E+product)/w,add(self.p,times(total.p,scale)))


def momentum(mass,velocity):
    b=times(velocity,1/C)
    check(dot(b,b)<1,'Velocity exceeds light speed')
    e=mass/(1-dot(b,b)).sqrt()
    return Four(e,times(b,e))


def pair(g1,g2,mass,mu,phi):
    g1.verify(0)
    g2.verify(0)
    total=g1+g2
    w=total.mass()
    check(w>2*mass,'Two-photon production threshold')
    axis=unit(g1.boost(total.flip()).p)
    n=cone(axis,mu,phi)
    value=(w*w/4-mass*mass).sqrt()
    a=Four(w/2,times(n,value))
    first=a.boost(total).verify(mass)
    second=a.flip().boost(total).verify(mass)
    check((total-first-second).error()<EPS,'Pair does not conserve four-momentum')
    return first,second,n


def combine(proton,electron,direction):
    proton.verify(MP)
    electron.verify(ME)
    check(abs(norm(direction)-1)<EPS,'Invalid emitted photon direction')
    total=proton+electron
    w=total.mass()
    check(-EPS<w-MP-ME<60,'Selected recombination energy outside the model')
    k=(w*w-MH*MH)/(2*(total.E-dot(total.p,direction)))
    light=Four(k,times(direction,k)).verify(0)
    return (total-light).verify(MH),light,w-MP-ME


def separate(total,n):
    # Inverse kinematic construction. Only used in the preparation step.
    w=total.mass()
    t=w-MP-ME
    check(t>0,'No relative motion')
    k=(t*(w+MP+ME)*(w-MP+ME)*(w+MP-ME)).sqrt()/(2*w)
    p=Four((MP*MP+k*k).sqrt(),times(n,-k))
    e=Four((ME*ME+k*k).sqrt(),times(n,k))
    return p.boost(total).verify(MP),e.boost(total).verify(ME)


def total_bw(w):
    # Total cross section for unpolarized photons, square metres.
    if w<=2*ME:return ZERO
    b=(1-(2*ME/w)**2).sqrt()
    area=PI*RE**2/2*(1-b*b)
    return area*((3-b**4)*((1+b)/(1-b)).ln()-2*b*(2-b*b))


def differential_bw(w,x):
    # d sigma/d cos(theta*) in square metres from the spin sum.
    check(abs(x)<=1,'Invalid cosine')
    if w<=2*ME:return ZERO
    z=1-(2*ME/w)**2
    b=z.sqrt()
    y=1-x*x
    distribution=(1+2*z*y-z*z*(1+y*y))/(1-z*x*x)**2
    return 2*PI*(RE*ME/w)**2*b*distribution


def opal(w):
    for j,(lo,hi,val,stat,syst) in enumerate(OPAL):
        if lo<=w/D('1e9')<hi:
            return j,(val,stat,syst),BANDS[int(j>=4)]
    raise ValueError('No measured proton cross section for this energy bin')


def uniform(rng):
    return (D(rng.getrandbits(112))+HALF)/D(1<<112)


def azimuth(rng):
    # Uniform on the circle without finite-precision trigonometry.
    while True:
        x=2*uniform(rng)-1
        y=2*uniform(rng)-1
        r=x*x+y*y
        if 0<r<1:
            s=r.sqrt()
            return x/s,y/s


def proton_angle(rng,w):
    weights=opal(w)[2]
    t=sum(weights)*uniform(rng)
    for i,weight in enumerate(weights):
        t-=weight
        if t<=0:return (i+uniform(rng))/10 * (-1 if rng.getrandbits(1) else 1)
    raise ArithmeticError('OPAL sampling')


def electron_angle(rng,w):
    # Proposal proportional to 1/(1-beta^2*x^2). The trace factor times
    # this denominator is at most 5, since t*(2-t)<=1 and t is in [0,2].
    check(2*ME<w<100*ME,'Breit-Wheeler sampling range')
    b=(1-(2*ME/w)**2).sqrt()
    a=((1+b)/(1-b)).ln()
    while True:
        expz=((2*uniform(rng)-1)*a).exp()
        u=(expz-1)/(expz+1)
        t=2*(1-b*b)/(1-u*u)
        if 5*uniform(rng)<2*(1+u*u)+t*(2-t)*(1-u*u):return u/b
