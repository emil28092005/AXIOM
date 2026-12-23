"""Leachman et al. (2009), Eqs. 31, 32, Tables 4–7, parahydrogen.
Reference only. Neither simulation nor fitting imports this module.
"""
from math import exp, fsum, isfinite, sqrt

# SI units except for molar density (mol/dm³), pressure (MPa),
# and molar mass (g/mol). See references in PROTOCOL.md.
TC=32.938
NC=15.538
R=8.314472
M=2.01588

# Exponential ideal-gas terms in the reduced Helmholtz energy.
IDEAL=((4.30256,-15.1496751472),(13.0289,-25.0925982148),
       (-47.7365,-29.4735563787),(50.0013,-35.4059141417),
       (-18.6261,-40.724998482),(.993973,-163.7925799988),(.536078,-309.2173173842))

# (coefficient, temperature exponent, density exponent, damping)
# The final two terms of this list carry exp(-delta).
POWERS=((-7.33375,.6855,1,0),(.01,1.,4,0),(2.60375,1.,1,0),(4.66279,.489,1,0),
        (.682390,.774,2,0),(-1.47078,1.133,2,0),(.135801,1.386,3,0),
        (-1.05327,1.619,1,1),(.328239,1.162,3,1))
GAUSSIANS=(
    (-.0577833,3.96,2,-1.7437,-.194,.8048,1.5487),
    (.0449743,5.276,1,-.5516,-.2019,1.5248,.1785),
    (.0703464,.99,3,-.0634,-.0301,.6648,1.28),
    (-.0401766,6.791,1,-2.1341,-.2383,.6832,.6319),
    (.119510,3.19,1,-1.777,-.3253,1.493,1.7104),
)


def terms(delta,tau):
    """Value, log-density and log-temperature derivatives of the
    logarithm of its magnitude, then both second derivatives.
    """
    for coeff,t,d,l in POWERS:
        damp=l*delta
        yield coeff*tau**t*delta**d*exp(-damp),d-damp,t,-damp,0.
    for coeff,t,d,phi,beta,gamma,center in GAUSSIANS:
        x=delta-center
        y=tau-gamma
        value=coeff*tau**t*delta**d*exp(phi*x*x+beta*y*y)
        yield (value,d+2*phi*delta*x,t+2*beta*tau*y,
               2*phi*delta*(delta+x),2*beta*tau*(tau+y))


def derivatives(T,n):
    tau=TC/T
    tab=list(terms(n/NC,tau))
    z=1.+fsum(a*w for w,a,b,c,d in tab)
    stiffness=1.+fsum(w*(a*(a+1)+c) for w,a,b,c,d in tab)
    thermal=1.+fsum(w*a*(1-b) for w,a,b,c,d in tab)
    cv0=1.5+fsum(u*(tau*v)**2*exp(tau*v)/(1.-exp(tau*v))**2 for u,v in IDEAL)
    cv=cv0-fsum(w*(b*(b-1)+d) for w,a,b,c,d in tab)
    return z,stiffness,thermal,cv


def state(T,n):
    z,w,x,cv=derivatives(T,n)
    if not (w>0. and cv>0.):
        raise ValueError('Unstable reference branch')
    cp=cv+x*x/w
    RT=R*T
    kt=n*RT*w/1000.
    ks=kt*cp/cv
    return dict(T_K=T,p_MPa=n*RT*z/1000.,n_mol_L=n,rho_kg_m3=n*M,
                K_T_MPa=kt,K_S_MPa=ks,c_T_m_s=sqrt(1.e6*kt/(n*M)),
                sound_m_s=sqrt(1.e6*ks/(n*M)),cv_kJ_kg_K=cv*R/M,cp_kJ_kg_K=cp*R/M)


def liquid(T,p):
    """Dense liquid root near the study points only. No phase selection."""
    if not (14.<=T<=18. and 0.<=p<=1.):
        raise ValueError('Outside the reference interval in this study')
    lo,hi=32.,43.
    for i in range(60):
        n=(lo+hi)/2
        z,w,_,_=derivatives(T,n)
        if w<=0. or not isfinite(z):
            raise ValueError('Unstable branch in interval')
        if n*R*T*z/1000.<p:
            lo=n
        else:
            hi=n
    result=state(T,(lo+hi)/2)
    if abs(result['p_MPa']-p)>1.e-10:
        raise ValueError('No matching pressure in dense interval')
    return result


if __name__=='__main__':
    from run import CONDITIONS
    for name,T,p in CONDITIONS:
        print(name,liquid(T,p))
