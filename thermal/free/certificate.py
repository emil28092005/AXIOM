"""An upper bound for <H>/N in K, independent of all AXIOM force tables.

Pure Python. All inequalities through the final reported bound use rationals
or directed integer arithmetic. See CERTIFICATE.md for the derivation.
"""
from argparse import ArgumentParser
from collections import Counter
import csv
from fractions import Fraction as R
from functools import lru_cache
from math import isqrt
from pathlib import Path
from read import Recording,COUNT,check

S=R(2,5)
BOHR=R('.529177210544')
K=R('315775.0248')
LAM=R('12.03302473882789')
M=2*R('1.00782503223')*R('103.64269652680505')/R('8.617333262145e-5')
Q=10**50
Z=10**25
B=72
L=1<<B


def ceil(n,d=1):
    return -((-n)//d)


def exponential(x):
    """Integer bounds on Q*exp(-x). No call to exp, log or a math library."""
    if x<0:
        a,b=exponential(-x)
        return Q*Q//b,ceil(Q*Q,a)
    if x>=200:
        return 0,1   # e^200 > 2^200 > Q
    n,d=x.numerator,x.denominator*L
    a,b=Q-ceil(n*Q,d),ceil(Q*d,d+n)
    for _ in range(B):
        a,b=a*a//Q,ceil(b*b,Q)
    return a,b


def atan_inv(n):
    low=sum(R((-1)**i,(2*i+1)*n**(2*i+1)) for i in range(16))
    return low,low+R(1,33*n**33)


def sqrt_pi():
    p,q=atan_inv(5)
    x,y=atan_inv(239)
    return isqrt((16*p-4*y)*Z**2//1),isqrt((16*q-4*x)*Z**2//1)+1


def rep(x):
    return exponential(R('1.5671')*x+R('.00993')*x*x-R('1.713'))[1]


def upper_sg(a,b):
    """An upper bound (units Z K) on the analytic potential for x in [a,b]."""
    u=rep(a)
    if a>0:
        damp=exponential(max(0,R('8.248')/a-1)**2)[0]
        c=max(a,min(b,R('143.1')/R('430.4')))
        minimum=R('215.2')*c*c-R('143.1')*c+R('4813.9')
        lower=R('12.14')/b**6+minimum/b**10
        u-=(damp*lower)//1
    return ceil(u*K*Z,Q)


def check_tail():
    a=40/BOHR
    check(a>R('8.248') and R('1.5671')*a>6 and rep(a)*a**6<Q*R('12.14'),
          'Unverified sign of tail')


class Bound:
    def __init__(self,grid):
        check_tail()
        self.grid=grid
        self.limit=40*grid
        self.pi=sqrt_pi()
        # Round probabilities outwards. Far enough from the peak, a
        # lower bound of zero suffices even for negative pair energies.
        self.low=[]
        self.high=[]
        for i in range(self.limit*2+5):
            a,b=exponential(R(i*i,4*grid*grid)/(S*S))
            self.low.append(a*Z//Q)
            self.high.append(ceil(b*Z,Q))
        self.radius=max(i for i,v in enumerate(self.low) if v)+2
        self.positive=[]
        self.negative=[0]*self.limit
        scale=1/(grid*BOHR)
        for i in range(self.limit):
            v=upper_sg(i*scale,(i+1)*scale)
            if v>=0:
                self.positive.append((i,v*(i+1)))
            else:
                self.negative[i]=i*v

    @lru_cache(maxsize=None)
    def pair(self,j):
        """Upper bound in units Z K for centre distance in [j,j+1]/grid."""
        check(0<j<self.limit,'Unexpected or sub-grid separation')
        hi,lo=self.high,self.low
        pos=0
        for i,v in self.positive:
            pos+=v*(hi[max(0,abs(i-j)-1)]-lo[i+j+2])
        neg=0
        values=self.negative
        for i in range(max(0,j-self.radius),min(self.limit,j+self.radius+1)):
            if values[i]:
                t=lo[abs(i-j)+1]-hi[i+j]
                if t>0:
                    neg+=values[i]*t
        a,b=self.pi
        # One Z from V, one from the exponential, one from sqrt(pi).
        return ceil((R(pos,j*a)+R(neg,(j+1)*b))/(2*S*self.grid))

    def measure(self,x):
        r=[tuple(map(R,row)) for row in x.r]  # exact binary64 coordinates
        hist=Counter()
        for i,p in enumerate(r):
            for q in r[:i]:
                d2=sum((v-w)**2 for v,w in zip(p,q))
                hist[isqrt((d2*self.grid**2)//1)]+=1
        check(sum(hist.values())==4560,'Unexpected number of pairs')
        potential=R(sum(n*self.pair(j) for j,n in hist.items()),Z*COUNT)
        kinetic=M*sum(R(v)**2 for row in x.v for v in row)/(2*COUNT)
        zero=3*LAM/(4*S*S)
        return kinetic,zero,potential,kinetic+zero+potential


def decimal_up(r):
    n=ceil(r*10**6)
    return ('-' if n<0 else '')+str(abs(n)//10**6)+'.'+str(abs(n)%10**6).zfill(6)


def measure(paths,grid,ticks):
    bounds=Bound(grid)
    for filename in paths:
        s=Recording(filename)
        check(s.sigma==float(S),'Use a recording at sigma=0.40 angstrom')
        for t in ticks or [s.fs]:
            fields=bounds.measure(s.frame(t))
            yield [Path(filename).name,t,grid,*map(decimal_up,fields)]


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('paths',nargs='+',type=Path)
    parser.add_argument('--grid',type=int,default=400,choices=(100,200,400,800,1600))
    parser.add_argument('--fs',type=int,nargs='+')
    opts=parser.parse_args()
    print('file,fs,bins_per_A,kinetic_K,localization_K,potential_upper_K,energy_upper_K',flush=True)
    for row in measure(opts.paths,opts.grid,opts.fs):
        print(*row,sep=',',flush=True)


if __name__=='__main__':
    main()
