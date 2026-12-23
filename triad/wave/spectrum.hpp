#pragma once
#include "grid.hpp"
#include <numeric>

namespace wave {
inline double real_dot(const List &a,const List &b) {
    return std::inner_product(a.begin(),a.end(),b.begin(),0.);
}
inline void normalize(List &v) {
    double s=std::sqrt(real_dot(v,v));
    need(std::isfinite(s) && s>1.e-16,"Degenerate vector");
    for(double &r:v)r/=s;
}
struct Level {double energy;List phi;};

// Negative energies of -alpha d^2/dr^2 + U2(r). Dirichlet walls outside
// the relevant interval. Refine first, then sample back onto the FFT mesh.
inline std::vector<Level> levels(const Grid &g,const Surface &s,int end,int subdivision,double wall) {
    int m=end*subdivision-1;
    double h=g.dx/subdivision;
    double a=alpha/(h*h);
    List d(m);
    for(int i=0;i<m;i++)d[i]=s.value(g.origin+(i+1)*h,100.,wall)+2*a;
    auto safe=[](double z){return std::abs(z)>1.e-24?z:-1.e-24;};
    auto count=[&](double energy) {
        double pivot=safe(d[0]-energy);
        int n=pivot<0;
        for(int i=1;i<m;i++){
            pivot=safe(d[i]-energy-a*a/pivot);
            n+=pivot<0;
        }
        return n;
    };
    int total=count(0.);
    need(total>0 && total<=32 && count(-6.)==0,"Invalid number of vibrational levels");
    std::vector<Level> out;
    List b(m),q(m);
    for(int k=0;k<total;k++) {
        double lo=-6.,hi=0.;
        for(int i=0;i<54;i++) {
            double e=(lo+hi)*.5;
            if(count(e)<=k)lo=e;
            else hi=e;
        }
        double energy=(lo+hi)*.5;
        // A small spectral shift keeps the inverse iteration nonsingular.
        double shift=energy-1.e-8;
        b[0]=safe(d[0]-shift);
        for(int i=1;i<m;i++)b[i]=safe(d[i]-shift-a*a/b[i-1]);
        for(int i=0;i<m;i++)q[i]=std::sin((i+1)*.007+.51*k)+.1;
        for(int pass=0;pass<4;pass++) {
            for(int i=1;i<m;i++)q[i]+=q[i-1]*a/b[i-1];
            q.back()/=b.back();
            for(int i=m-2;i>=0;i--)q[i]=(q[i]+a*q[i+1])/b[i];
            normalize(q);
        }
        List phi(end);
        for(int i=1;i<end;i++)phi[i]=q[i*subdivision-1];
        normalize(phi);
        out.push_back({energy,std::move(phi)});
    }
    return out;
}

struct Spectrum {
    int end;
    std::vector<Level> modes;
    explicit Spectrum(const Grid &g,const Surface &s,double wall=1.,double boundary=6.5) {
        end=int((boundary-g.origin)/g.dx);
        need(end>20 && end<g.n,"Invalid pair cutoff");
        auto a=levels(g,s,end,8,wall);
        auto b=levels(g,s,end,16,wall);
        need(a.size()==b.size(),"Unstable vibrational count");
        for(size_t k=0;k<a.size();k++){
            auto &u=a[k]; auto &v=b[k];
            double sign=real_dot(u.phi,v.phi)<0.?-1.:1.;
            v.energy=(4*v.energy-u.energy)/3.;
            for(int i=0;i<end;i++)v.phi[i]=(4*v.phi[i]-sign*u.phi[i])/3.;
            for(const auto &prior:modes){
                double c=real_dot(v.phi,prior.phi);
                need(std::abs(c)<1.e-5,"Bad pair eigenspace");
                for(int i=0;i<end;i++)v.phi[i]-=c*prior.phi[i];
            }
            normalize(v.phi);
            need(v.energy<0.,"Ambiguous vibrational level");
            modes.push_back(std::move(v));
        }
    }
};

struct Component {
    List populations;
    // Negative k_R weight calculated with a smooth spatial gate.
    double bound=0.,regional=0.,outgoing=0.,incoming=0.,energy=0.;
};
struct Products { Component left,right; };

class Detector {
    const Grid &g;
    const Spectrum &s;
    Field shifts;
public:
    Detector(const Grid &grid,const Spectrum &spectrum):g(grid),s(spectrum) {
        shifts.resize(s.end*g.n);
        for(int i=0;i<s.end;i++)for(int j=0;j<g.n;j++)
            shifts[i*g.n+j]=phase(-.5*g.x[i]*g.k[j]);
    }
    // r=x, R=y+x/2 for the left H2 channel. Swap x and y for the right
    // channel. Holding y fixed during projection would mix internal
    // vibration with recoil. The shear is unitary per r via the FFT.
    Field jacobi(const Field &f,bool right) const {
        Field phi(s.end*g.n);
        for(int i=0;i<s.end;i++) {
            C *p=phi.data()+i*g.n;
            for(int j=0;j<g.n;j++)p[j]=f[right?i*g.n+j:j*g.n+i];
            fft(p,g);
            for(int j=0;j<g.n;j++)p[j]*=shifts[i*g.n+j];
            fft(p,g,true);
        }
        return phi;
    }
    Component project(const Field &phi,double threshold,bool momenta=true) const {
        Component c;
        Field channel(g.n);
        int first=int(std::ceil((threshold-g.origin)/g.dx));
        int last=int(std::floor((g.length-.5)/g.dx));
        // At fixed R>=10, 0<=r<=6.5 implies the spectator gap is
        // >=6.75. The two measured arrangements have disjoint support.
        need(first>=0 && last<=g.n && last>first,"Asymptotic region not present");
        for(int i=0;i<s.end;i++)for(int j=first;j<last;j++)
            c.regional+=std::norm(phi[i*g.n+j]);
        for(const auto &state:s.modes) {
            std::fill(channel.begin(),channel.end(),C{});
            for(int i=0;i<s.end;i++) {
                double d=state.phi[i];
                const C *p=phi.data()+i*g.n;
                for(int j=first;j<last;j++)channel[j]+=p[j]*d;
            }
            double weight=sum_norm(channel);
            c.populations.push_back(weight);
            c.bound+=weight;
            c.energy+=state.energy*weight;
            if(momenta){
                // Taper only for the sign of momentum. 'bound' itself
                // always uses the hard spatial measurement window.
                for(int j=first;j<last;j++) {
                    double distance=std::min(j-first,last-1-j)*g.dx;
                    channel[j]*=.5-.5*std::cos(pi*std::min(1.,distance));
                }
                fft(channel.data(),g);
                for(int j=0;j<g.n;j++) {
                    double p=std::norm(channel[j])/g.n;
                    if(j==0 || j==g.n/2) { c.outgoing+=.5*p; c.incoming+=.5*p; }
                    else if(j<g.n/2)c.outgoing+=p;
                    else c.incoming+=p;
                }
            }
        }
        need(c.bound<=c.regional+1.e-10,"Non-orthogonal projection");
        return c;
    }
    Products measure(const Field &f,double threshold=10.,bool momenta=true) const {
        return {project(jacobi(f,false),threshold,momenta),project(jacobi(f,true),threshold,momenta)};
    }
};
}
