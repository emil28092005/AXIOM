#pragma once
#include "axiom_triad.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace wave {
using C=std::complex<double>;
using Field=std::vector<C>;
using List=std::vector<double>;
constexpr double pi=std::numbers::pi_v<double>;
constexpr double amu=103.64269652680505;
constexpr double H=1.00782503223;
constexpr double hbar=.6582119569509067; // eV fs
constexpr double alpha=hbar*hbar/(H*amu); // hbar^2 / mass_H, eV A^2
inline void need(bool ok,const std::string &message) {
    if (!ok) throw std::runtime_error(message);
}

struct Surface {
    std::array<double,AXTR_COEFFICIENTS> data{};
    explicit Surface(const std::string &path) {
        std::ifstream input(path,std::ios::binary);
        input.read(reinterpret_cast<char *>(data.data()),sizeof(data));
        need(input.good() && input.peek()==std::char_traits<char>::eof() && axtr_valid(data.data()),
            "Invalid potential file");
    }
    // The FCI table begins at 0.25 A. Continue into the classically
    // forbidden region with matching value and slope, capped at high V.
    // The continuation never modifies V on the actual electronic grid.
    double value(double x,double y=100.,double wall=1.) const {
        const double a=std::max(.25,x),b=std::max(.25,y);
        axtr_state s={H,H,H,-a,0.,b};
        need(!axtr_run(data.data(),s,1,nullptr),"Electronic query failed");
        auto repel=[wall](double d,double slope) {
            if (d>=.25) return 0.;
            double z=(.25-d)/.25;
            return std::min(95.,-slope*z*.25+wall*70.*z*z);
        };
        return s[11]+repel(x,s[13])+repel(y,-s[15]);
    }
};

inline C phase(double radians) {return {std::cos(radians),std::sin(radians)};}
inline double square(double a){return a*a;}
inline double sum_norm(const Field &f) {
    double sum=0.;
    for(auto z:f)sum+=std::norm(z);
    return sum;
}
inline double distance(const Field &a,const Field &b) {
    need(a.size()==b.size(),"Different field lengths");
    double total=0.;
    for(size_t i=0;i<a.size();i++)total+=std::norm(a[i]-b[i]);
    return std::sqrt(total);
}
inline int invert(int i,int n) {
    int m=0;
    for(;n>1;n/=2,i/=2)m=2*m+(i&1);
    return m;
}

struct Grid {
    int n;
    double length,dx,origin,dt;
    Field roots,pot,kin,half;
    List x,k,u;
    Grid(int size,double width,double step,double left=-.5)
        : n(size),length(width),dx(width/size),origin(left),dt(step) {
        need(n>=256 && n<=2048 && (n&(n-1))==0,"Grid size must be 256, 512, 1024 or 2048");
        need(length>=8 && length<=52 && std::abs(step)<=.1 && step!=0.,"Invalid grid");
        roots.resize(n);
        x.resize(n);
        k.resize(n);
        kin.resize(n*n);
        pot.resize(n*n);
        half.resize(n*n);
        u.resize(n*n);
        for(int i=0;i<n;++i) {
            x[i]=origin+dx*i;
            k[i]=(i<n/2?i:i-n)*(2.*pi/length);
            roots[i]=phase(-2.*pi*i/n);
        }
        // In coordinates x = r2 - r1 and y = r3 - r2, remove total COM
        // motion. T = hbar^2 (kx^2 + ky^2 - kx ky) / mass_H.
        for(int i=0;i<n;++i) {
            const int ii=invert(i,n);
            for(int j=0;j<n;++j)
                kin[ii*n+invert(j,n)]=phase(-dt*kinetic(i,j)/hbar)/double(n*n);
        }
    }
    double kinetic(int a,int b) const {
        // The Nyquist mode is its own negative. Its first derivative
        // vanishes on the real-space nodes. Keeping a signed cross term
        // here would violate T(k) = T(-k) on the two Nyquist lines.
        double mixed=(a==n/2 || b==n/2)?0.:k[a]*k[b];
        return alpha*(square(k[a])+square(k[b])-mixed);
    }
    void set(int i,double value) {
        u[i]=value;
        half[i]=phase(-.5*dt*value/hbar);
        pot[i]=half[i]*half[i];
    }
    void surface(const Surface &s,double wall=1.) {
        for(int j=0;j<n;++j)for(int i=0;i<=j;++i) {
            double e=s.value(x[i],x[j],wall);
            set(j*n+i,e);
            if(i!=j)set(i*n+j,e);
        }
    }
    void prepare(Field &f) const {
        for(size_t i=0;i<f.size();++i)f[i]*=half[i];
    }
    void finish(Field &f) const {
        for(size_t i=0;i<f.size();++i)f[i]*=std::conj(half[i]);
    }
    Field launch(double e,double delay,double sigma,double near=7.) const {
        double v=std::sqrt(2*e/(H*amu)), q=-H*amu*v/hbar;
        double a=near+v*std::max(-delay,0.), b=near+v*std::max(delay,0.);
        need(std::min(a,b)>5*sigma+origin && std::max(a,b)<length+origin-5*sigma
            && std::abs(q)+3./sigma<pi/dx,"Initial packet does not fit");
        Field out(n*n);
        for(int j=0;j<n;++j)for(int i=0;i<n;++i) {
            double z=x[i]-a,w=x[j]-b;
            out[j*n+i]=std::exp(-.25*(square(z/sigma)+square(w/sigma)))*phase(q*(z+w));
        }
        double t=1./std::sqrt(sum_norm(out));
        for(auto &z:out)z*=t;
        return out;
    }
};

// CPU transform in natural frequency order. This implementation is also
// used for independent diagnostics, never to execute the GPU steps.
inline void fft(C *p,const Grid &g,bool inverse=false) {
    int n=g.n;
    int j=0;
    for(int i=1;i<n;i++) {
        int b=n/2;
        for(;j&b;b/=2)j^=b;
        j^=b;
        if(i<j)std::swap(p[i],p[j]);
    }
    for(int gap=1;gap<n;gap*=2) {
        int step=n/(gap*2);
        for(int m=0;m<n;m+=gap*2)for(int i=0;i<gap;i++) {
            C w=g.roots[i*step];
            C a=p[m+i],b=p[m+i+gap]*(inverse?std::conj(w):w);
            p[m+i]=a+b;
            p[m+i+gap]=a-b;
        }
    }
    if(inverse)for(int i=0;i<n;i++)p[i]/=n;
}

inline void transpose(Field &f,int n) {
    constexpr int stride=32;
    for(int i=0;i<n;i+=stride)for(int j=0;j<=i;j+=stride)
        for(int y=i;y<i+stride;y++)for(int x=j;x<std::min(y,j+stride);x++)
            std::swap(f[y*n+x],f[x*n+y]);
}
inline void fft2(Field &f,const Grid &g,bool inverse=false) {
    for(int j=0;j<2;j++) {
        for(int i=0;i<g.n;i++)fft(f.data()+i*g.n,g,inverse);
        transpose(f,g.n);
    }
}
inline void reference(Field &f,const Grid &g,int count) {
    int n=g.n;
    Field kinetic(n*n);
    for(int i=0;i<n;i++)for(int j=0;j<n;j++)
        kinetic[i*n+j]=phase(-g.dt*g.kinetic(i,j)/hbar);
    g.prepare(f);
    for(int i=0;i<count;i++) {
        fft2(f,g);
        for(int j=0;j<n*n;j++)f[j]*=kinetic[j];
        fft2(f,g,true);
        for(int j=0;j<n*n;j++)f[j]*=g.pot[j];
    }
    g.finish(f);
}

struct Engine {
    virtual ~Engine()=default;
    virtual std::string device() const=0;
    virtual void load(const Field &)=0;
    virtual void steps(int count)=0;
    virtual Field state()=0;
};
std::unique_ptr<Engine> make_vulkan(const Grid &g,bool software=false);
}
