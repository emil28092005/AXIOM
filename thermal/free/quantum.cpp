#include "axiom_vacuum.h"
#include "space.hpp"
#include "../storage.hpp"
#include <iostream>
#include <charconv>
namespace vacuum {
template <class T> T number(const char *arg) {
    auto last = arg + std::strlen(arg);
    T x{};
    auto [end, error] = std::from_chars(arg, last, x);
    require(error == std::errc{} && end == last, "Invalid numeric input");
    return x;
}

struct PathRun {
    u32 checksum, time, p, sweeps;
    double t;
    u64 seed;
    response::Paths paths;
    void validate() const {
        require(time <= AXVC_MAX_FS && time % AXVC_FRAME_FS == 0 &&
                    between(t, 3., 12.) && p >= 16 && p <= 256 && std::has_single_bit(p) &&
                    sweeps >= 10 && sweeps % 10 == 0 && sweeps <= 50000 && seed > 0,
                "Use 3..12 K, P=16..256 (powers of two), 10..50000 sweeps by tens, positive seed");
    }
    void save(const fs::path &root) const {
        Checkpoint s;
        s.data = "AXVQ0001";
        s.put(checksum);
        s.put(time);
        s.put(p);
        s.put(sweeps);
        s.put(t);
        s.put(seed);
        for (auto &row : paths)
            s.put(row);
        s.put(s.checksum(s.data.size()));
        storage::publish(root / "paths.axz", s.data);
    }
    static PathRun load(const fs::path &input) {
        Checkpoint s;
        s.data = readSmall(input);
        require(s.data.starts_with("AXVQ0001"), "Expected free quantum paths");
        PathRun q{s.get<u32>(),s.get<u32>(),s.get<u32>(),s.get<u32>(),s.get<double>(),s.get<u64>(),{}};
        q.validate();
        require(s.data.size() == 44 + q.p * sizeof(Sites), "Wrong path size");
        q.paths.resize(q.p);
        for (auto &row : q.paths) {
            row = s.get<Sites>();
            for (auto &x : row)
                require(finite(x) && extent(x) < 3.e5, "Invalid free path coordinate");
        }
        require(s.get<u32>() == s.checksum(s.data.size()-4), "Damaged path file");
        return q;
    }
};

inline double closest(const Sites &r, int id) {
    double d = 1.e15;
    for (int i = 0; i < count; ++i)
        if (i != id)
            d = std::min(d,length2(r[i]-r[id]));
    return std::sqrt(d);
}

inline void geometry(std::ostream &o, const Sites &r, const response::Paths &paths, double spread, int id) {
    Structure g(r);
    const auto c = mean(r);
    double maxR=0;
    for (auto &p:r)
        maxR=std::max(maxR,norm(p-c));
    int sum=0,all=0;
    for (auto &plane:paths) {
        auto n=Structure(plane).biggest();
        sum+=n;
        all+=n==count;
    }
    o<<','<<State{r}.radius()<<','<<spread<<','<<maxR<<','<<g.biggest()<<','<<g.edges<<','
     <<double(sum)/paths.size()<<','<<double(all)/paths.size()<<','<<id+1<<','<<closest(r,id)
     <<','<<c.x<<','<<c.y<<','<<c.z;
}
constexpr auto columns=",Rg_A,spread_A,max_R_A,largest,edges,mean_slice_group,whole_slices,marker,nearest_A,cx,cy,cz";

void sample(const fs::path &input,const fs::path &root,PathRun a) {
    a.validate();
    std::unique_ptr<axvc_world,decltype(&axvc_close)> w(axvc_restore(input.c_str()),axvc_close);
    if(!w) throw std::runtime_error(axvc_error());
    axvc_frame f{};
    if(axvc_read(w.get(),int(a.time/AXVC_FRAME_FS),&f)) throw std::runtime_error(axvc_error());
    Checkpoint source;
    source.data=readSmall(input,48000000);
    a.checksum=source.checksum(source.data.size()-4);
    Sites r{};
    for(int i=0;i<count;++i) {
        auto x=f.position[i];
        r[i]={x.x,x.y,x.z};
    }
    require(fs::create_directories(root),"Use a new output directory");
    OpenChain q(Space{},r,int(a.p),a.t,a.seed);
    std::ostringstream track;
    track<<std::setprecision(17)<<"sweep,K_K,U_K,E_K,translations,bridges"<<columns<<"\n";
    for(u32 j=0;j<=a.sweeps;j+=10) {
        if(j)
            for(int i=0;i<10;++i) q.sweep();
        const auto center=q.centres();
        const double k=q.kinetic(),u=q.energy();
        track<<j<<','<<k<<','<<u<<','<<k+u<<','<<(j?double(q.accepted)/q.moves:0.)
             <<','<<(j?double(q.replaced)/q.bridges:0.);
        geometry(track,center,q.positions,q.radius(),int(f.outer)-1);
        track<<'\n';
        if(j%200==0 || j==a.sweeps)
            std::cout<<j<<'/'<<a.sweeps<<" sweeps  E/N "<<k+u<<" K  Rg "<<State{center}.radius()
                     <<" A  group "<<Structure(center).biggest()<<std::endl;
    }
    a.paths=std::move(q.positions);
    storage::publish(root/"sample.csv",track.str());
    a.save(root);
}

void motion(const fs::path &input,const fs::path &root,u32 fs,u32 sub,u32 workers,u64 seed,int target,Vec d) {
    require(fs>=10 && fs<=20000 && fs%10==0 && std::has_single_bit(sub) && sub<=8 &&
                workers>=1 && workers<=16 && seed>0 && target>=0 && target<=count && norm(d)<=3000.00000001,
            "Use 10..20000 fs by tens, 1,2,4,8 subdivisions, 1..16 threads, positive seed, id 0..96");
    auto a=PathRun::load(input);
    OpenRing z(a.paths,a.t,seed,1./sub,int(workers));
    auto initial=z.read();
    int id=target?target-1:State{initial.r}.outer();
    const double work=z.impulse(id,d*1.e-5);
    require(fs::create_directories(root),"Use a new output directory");
    std::ostringstream track;
    track<<std::setprecision(17)<<"fs,Kext_eV,springs_eV,U_eV,Hext_eV,work_eV,residual_eV"
         <<columns<<",vx,vy,vz\n";
    Checkpoint seq;
    seq.data="AXVY0001";
    seq.put(a.checksum);seq.put(a.time);seq.put(a.p);seq.put(a.sweeps);seq.put(a.t);seq.put(a.seed);
    seq.put(fs);seq.put(sub);seq.put(seed);seq.put(u32(id+1));seq.put(d);
    for(u32 t=0;t<=fs;t+=10) {
        if(t)
            for(u32 i=0;i<10*sub;++i) z.step();
        auto y=z.read();
        const double residual=y.total()-initial.total()-work;
        require(std::isfinite(residual) && std::abs(residual)<1.,"Unstable integration");
        track<<t<<','<<y.kinetic<<','<<y.spring<<','<<y.potential<<','<<y.total()<<','<<work<<','<<residual;
        geometry(track,y.r,z.system.r,z.spread(y.r),id);
        auto v=y.meanVelocity();
        track<<','<<v.x<<','<<v.y<<','<<v.z<<'\n';
        seq.put(y.r);
        seq.put(y.v);
        if(t%500==0 || t==fs)
            std::cout<<t<<'/'<<fs<<" fs  dH "<<residual<<" eV  Rg "<<State{y.r}.radius()
                     <<" A  group "<<Structure(y.r).biggest()<<std::endl;
    }
    for(auto &row:z.system.r)seq.put(row);
    for(auto &row:z.system.v)seq.put(row);
    seq.put(seq.checksum(seq.data.size()));
    storage::publish(root/"motion.csv",track.str());
    storage::publish(root/"motion.axy",seq.data);
}
} // namespace vacuum

int main(int argc,char **argv) {
    using namespace vacuum;
    try {
        if(argc==9 && std::string_view(argv[1])=="sample")
            sample(argv[2],argv[3],PathRun{0,number<u32>(argv[4]),number<u32>(argv[6]),number<u32>(argv[7]),
                                               number<double>(argv[5]),number<u64>(argv[8]),{}});
        else if((argc==8||argc==12) && std::string_view(argv[1])=="motion")
            motion(argv[2],argv[3],number<u32>(argv[4]),number<u32>(argv[5]),number<u32>(argv[6]),
                   number<u64>(argv[7]),argc==12?number<int>(argv[8]):0,
                   argc==12?Vec{number<double>(argv[9]),number<double>(argv[10]),number<double>(argv[11])}:Vec{});
        else {
            std::cout<<"axiom-vacuum-paths sample FILE.axu NEW_DIR FRAME_FS T_K P SWEEPS SEED\n"
                     <<"axiom-vacuum-paths motion FILE.axz NEW_DIR DURATION_FS SUBSTEPS THREADS SEED [ID VX VY VZ]\n";
            return argc==2 && std::string_view(argv[1])=="--help"?0:2;
        }
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
