#pragma once
#include "spectrum.hpp"
#include <bit>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <span>
#include <zlib.h>

namespace wave {
namespace fs=std::filesystem;
static_assert(std::endian::native==std::endian::little && sizeof(C)==16 && sizeof(double)==8);

struct Plan {
    int points=1024,per_fs=100,time=88,frames_per_two=4;
    double length=28.,energy=1.8,delay=.5,sigma=.31,start=9.,wall=1.;
    bool verify=false,reverse=false,keep=false,software=false;
    fs::path table,output;
    int stride() const {return 2*per_fs/frames_per_two;}
    int frames() const {return time*per_fs/stride()+1;}
    void validate() const {
        need(points==1024 || points==2048,"Use 1024 or 2048 points per axis");
        need(per_fs>=50 && per_fs<=400 && frames_per_two>=1 && frames_per_two<=8 &&
            2*per_fs%frames_per_two==0,"Invalid integration or output stride");
        need(time>=2 && time<=160 && time*per_fs%stride()==0 && frames()<=641,
             "Time must be an integer number of frames in [2,160] fs");
        need(length>=20. && length<=52. && length/points<=.034 &&
            wall>=.2 && wall<=4. && energy>=.05 && energy<=2.5 &&
            std::abs(delay)<=16. && sigma>=.18 && sigma<=.65 &&
            start>=7 && start<=15,"Unsupported physical parameters");
        need(start-6.5>=5.*sigma,"Launch the initial packets at least five widths outside the cutoff");
    }
};

inline uint32_t checksum(const void *p,size_t bytes,uint32_t crc=0) {
    return uint32_t(crc32_z(crc,static_cast<const Bytef *>(p),bytes));
}

class Binary {
    std::ofstream out;
    uint32_t crc=0;
public:
    explicit Binary(const fs::path &path) {
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out.open(path,std::ios::binary);
    }
    void bytes(const void *p,size_t count) {
        out.write(static_cast<const char *>(p),count);
        crc=checksum(p,count,crc);
    }
    template<class T> void scalar(const T &x){bytes(&x,sizeof(x));}
    void values(std::span<const double> list){bytes(list.data(),list.size_bytes());}
    void close() {
        out.write(reinterpret_cast<const char *>(&crc),4);
        out.close();
    }
};

inline std::ofstream csv(const fs::path &path,const char *header) {
    std::ofstream f;
    f.exceptions(std::ios::badbit|std::ios::failbit);
    f.open(path);f<<std::setprecision(17)<<header<<'\n';
    return f;
}

struct Reading {
    double norm=0.,edge=0.,wall=0.,inside=0.,potential=0.,x=0.,y=0.,asymmetry=0.;
    std::vector<uint8_t> density;
    static constexpr int pixels=256;
    Reading(const Grid &g,const Field &f) {
        double side=g.origin+g.length-1.;
        List summed(pixels*pixels);
        int group=g.n/pixels;
        for(int j=0;j<g.n;j++)for(int i=0;i<g.n;i++) {
            size_t index=j*g.n+i;
            auto p=std::norm(f[index]);
            norm+=p;
            x+=g.x[i]*p;
            y+=g.x[j]*p;
            if(g.x[i]>side || g.x[j]>side || g.x[i]<g.origin+.24 || g.x[j]<g.origin+.24)edge+=p;
            if(g.x[i]<.25 || g.x[j]<.25)wall+=p;
            if(g.x[i]<6.5 || g.x[j]<6.5)inside+=p;
            potential+=g.u[index]*p;
            asymmetry+=std::norm(f[index]-f[i*g.n+j]);
            summed[(j/group)*pixels+i/group]+=p;
        }
        density.reserve(summed.size());
        for(double p:summed)
            density.push_back(uint8_t(std::clamp(std::lround(255.+14.*std::log(std::max(1.e-30,p))),0L,255L)));
    }
};

class Record {
    Binary binary;
    std::ofstream frames,vib,channels,integrity;
    const Plan &plan;
    const Spectrum &s;
    int count=0;
    uint32_t table_id;
public:
    double peak_edge=0.,peak_norm=0.,peak_wall=0.,e0=0.,peak_dE=0.;
    Products final;
    Record(const Plan &p,const Grid &g,const Spectrum &levels,const Surface &pes):
        binary(p.output/"motion.axw"),frames(csv(p.output/"frames.csv",
          "fs,norm,edge,wall,inside,U_eV,x_A,y_A,swap_l2,left_region,right_region,P12,P23,rest")),
        vib(csv(p.output/"levels.csv","fs,level,energy_eV,P12,P23")),
        channels(csv(p.output/"channels.csv",
          "fs,threshold_A,P12,P23,E12_eV,E23_eV,out12,out23,in12,in23")),
        integrity(csv(p.output/"integrity.csv","fs,norm,U_eV,K_eV,E_eV,dE_eV,upper_k")),
        plan(p),s(levels),table_id(checksum(pes.data.data(),sizeof(pes.data))) {
        binary.bytes("AXQW0001",8);
        for(int v:{p.points,Reading::pixels,p.per_fs,p.frames(),p.stride(),int(s.modes.size()),p.time})
            binary.scalar(uint32_t(v));
        binary.scalar(table_id);
        for(double v:{g.origin,g.length,g.dt,p.energy,p.delay,p.sigma,p.start,p.wall})binary.scalar(v);
        for(const auto &mode:s.modes)binary.scalar(mode.energy);
    }
    void energy(const Field &f,const Grid &g,double time,const Reading &r) {
        Field k=f;fft2(k,g);
        double total=0.,fast=0.;
        double high=.8*pi/g.dx;
        double coefficient=1./double(g.n*g.n);
        for(int j=0;j<g.n;j++)for(int i=0;i<g.n;i++) {
            double p=std::norm(k[j*g.n+i])*coefficient;
            total+=p*g.kinetic(i,j);
            if(std::abs(g.k[i])>=high || std::abs(g.k[j])>=high)fast+=p;
        }
        double e=total+r.potential;
        if(!count)e0=e;
        peak_dE=std::max(peak_dE,std::abs(e-e0));
        integrity<<time<<','<<r.norm<<','<<r.potential<<','<<total<<','<<e<<','<<e-e0<<','<<fast<<'\n';
    }
    void gate(const Products &p,double t,double threshold) {
        const auto &a=p.left,&b=p.right;
        channels<<t<<','<<threshold<<','<<a.bound<<','<<b.bound<<','<<a.energy<<','<<b.energy
            <<','<<a.outgoing<<','<<b.outgoing<<','<<a.incoming<<','<<b.incoming<<'\n';
    }
    void sample(int step,const Grid &g,const Detector &detector,const Field &f) {
        need(step==count*plan.stride(),"Inconsistent sample clock");
        Reading r(g,f);
        double time=step/double(plan.per_fs);
        peak_edge=std::max(peak_edge,r.edge);
        peak_wall=std::max(peak_wall,r.wall);
        peak_norm=std::max(peak_norm,std::abs(r.norm-1.));
        bool last=count==plan.frames()-1;
        if(count==0 || last || step%(8*plan.per_fs)==0 ||
           (time>=34 && time<=56 && step%plan.per_fs==0)) energy(f,g,time,r);
        Products p;
        bool detailed=(time>=plan.time-8 && step%(2*plan.per_fs)==0) || last || !count;
        if(detailed) {
            Field left=detector.jacobi(f,false),right=detector.jacobi(f,true);
            p={detector.project(left,10.),detector.project(right,10.)};
            gate(p,time,10.);
            for(double threshold:{11.,12.})gate({detector.project(left,threshold),detector.project(right,threshold)},time,threshold);
        } else p=detector.measure(f,10.,false);
        if(last)final=p;
        const auto &a=p.left,&b=p.right;
        double rest=1.-a.bound-b.bound;
        need(std::isfinite(r.norm) && peak_norm<1.e-7 && rest>=-1.e-5,"Loss of unitarity or invalid product projection");
        std::array<double,14> fields={time,r.norm,r.edge,r.wall,r.inside,r.potential,r.x,r.y,
                std::sqrt(r.asymmetry),a.regional,b.regional,a.bound,b.bound,rest};
        for(size_t j=0;j<fields.size();j++)frames<<(j?",":"")<<fields[j];
        frames<<'\n';
        for(size_t j=0;j<s.modes.size();j++)
            vib<<time<<','<<j<<','<<s.modes[j].energy<<','<<a.populations[j]<<','<<b.populations[j]<<'\n';
        binary.values(fields);
        binary.values(a.populations);binary.values(b.populations);
        binary.bytes(r.density.data(),r.density.size());
        if(last && plan.keep) {
            Binary raw(plan.output/"final.wfn");
            raw.bytes("AXWF0001",8);
            raw.scalar(table_id);
            raw.scalar(uint32_t(g.n));
            raw.scalar(time);
            raw.bytes(f.data(),f.size()*sizeof(C));
            raw.close();
        }
        if(!count || last || step%(4*plan.per_fs)==0) {
            std::cout<<time<<"/"<<plan.time<<" fs  P12 "<<a.bound<<"  P23 "<<b.bound
                <<"  edge "<<r.edge<<"  |dN| "<<peak_norm<<std::endl;
            frames.flush();
        }
        count++;
    }
    void close() {
        need(count==plan.frames(),"Incomplete sampling");
        binary.close();frames.close();vib.close();channels.close();integrity.close();
    }
};
} // namespace wave
