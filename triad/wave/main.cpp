#include "record.hpp"
#include <chrono>
#include <charconv>
#include <string_view>

namespace wave {
constexpr const char *usage=R"(Usage: axiom-wave TABLE.bin NEW_DIRECTORY [options]
GPU propagation of a wave packet for three collinear hydrogen nuclei.
Uses the AXIOM electronic surface. Requires Vulkan compute and shaderFloat64.

  --grid 1024|2048       Number of points per axis
  --length 28            Side of the grid in angstrom
  --substeps 100         Integration steps per fs
  --frames 4             Records per 2 fs (1 to 8, dividing 2*substeps)
  --fs 88                Total flight in fs
  --energy 1.8           Drift energy for each incoming atom in eV
  --delay 0.5            Arrival difference in fs, positive for late right atom
  --sigma 0.31           Initial standard deviation of each gap in angstrom
  --start 9              Distance of the closer atom in angstrom
  --wall 1               Stiffness multiplier in the extrapolated region r<0.25
  --verify               Compare complex amplitudes with CPU steps
  --reverse              Propagate the conjugate of the result back
  --raw                  Save the final complex field for independent analysis
  --software             Explicitly select a Vulkan CPU device
  --check-fft            Quick standalone test, does not take paths
)";
template<class T> T numeric(std::string_view s) {
    T number{};
    auto [p,err]=std::from_chars(s.data(),s.data()+s.size(),number);
    need(err==std::errc{} && p==s.data()+s.size() && std::isfinite(number),"Invalid argument "+std::string(s));
    return number;
}

Plan parse(int argc,char **argv) {
    need(argc>=3,usage);
    Plan p;
    p.table=argv[1];p.output=argv[2];
    for(int i=3;i<argc;i++) {
        std::string option=argv[i];
        auto next=[&](){need(++i<argc,"Missing value after "+option);return argv[i];};
        if(option=="--grid")p.points=numeric<int>(next());
        else if(option=="--length")p.length=numeric<double>(next());
        else if(option=="--substeps")p.per_fs=numeric<int>(next());
        else if(option=="--frames")p.frames_per_two=numeric<int>(next());
        else if(option=="--fs")p.time=numeric<int>(next());
        else if(option=="--energy")p.energy=numeric<double>(next());
        else if(option=="--delay")p.delay=numeric<double>(next());
        else if(option=="--sigma")p.sigma=numeric<double>(next());
        else if(option=="--start")p.start=numeric<double>(next());
        else if(option=="--wall")p.wall=numeric<double>(next());
        else if(option=="--verify")p.verify=true;
        else if(option=="--reverse")p.reverse=true;
        else if(option=="--raw")p.keep=true;
        else if(option=="--software")p.software=true;
        else throw std::runtime_error("Unknown option "+option);
    }
    p.validate();
    need(!fs::exists(p.output),"Output already exists");
    return p;
}

void selftest(bool software) {
    Grid g(256,12.,.01);
    Field f(g.n*g.n);
    for(int i=0;i<g.n*g.n;i++) {
        g.set(i,6.*std::sin(.003*i));
        f[i]=phase(i*.118+std::sin(.00037*i*i))/double(g.n);
    }
    for(int i=0;i<g.n;i++)for(int j=0;j<g.n;j++)
        need(g.kinetic(i,j)==g.kinetic((g.n-i)%g.n,(g.n-j)%g.n),"T is not even");
    auto engine=make_vulkan(g,software);
    auto start=f;
    engine->load(f);
    std::cout<<engine->device()<<"  "<<g.n<<" x "<<g.n<<std::endl;
    engine->steps(19);
    reference(f,g,19);
    auto z=engine->state();
    double error=distance(f,z);
    std::cout<<"GPU-CPU L2 error "<<error<<", norm "<<sum_norm(z)<<std::endl;
    need(error<1.e-10 && std::abs(sum_norm(z)-1.)<1.e-10,"FFT test failed");

    for(auto &a:z)a=std::conj(a);
    engine->load(z);
    engine->steps(19);
    z=engine->state();
    for(auto &a:z)a=std::conj(a);
    error=distance(start,z);
    std::cout<<"Inverse on all frequencies "<<error<<std::endl;
    need(error<1.e-11,"Non-reversible FFT evolution");
    // A single asymmetric plane wave has a known mixed-term phase.
    Grid h(256,12.,.011);
    int qx=13,qy=247;
    for(int j=0;j<h.n;j++)for(int i=0;i<h.n;i++){
        h.set(j*h.n+i,0.);
        f[j*h.n+i]=phase((qx*i+(qy-h.n)*j)*2.*pi/h.n)/double(h.n);
    }
    engine=make_vulkan(h,software);
    engine->load(f);engine->steps(5);
    C factor=phase(-5*h.dt*h.kinetic(qx,qy)/hbar);
    for(auto &v:f)v*=factor;
    error=distance(f,engine->state());
    std::cout<<"Plane wave L2 error "<<error<<std::endl;
    need(error<1.e-11,"Free wave test failed");
}

void run(const Plan &p) {
    auto begin=std::chrono::steady_clock::now();
    Surface surface(p.table);
    Grid g(p.points,p.length,1./p.per_fs);
    g.surface(surface,p.wall);
    auto start=g.launch(p.energy,p.delay,p.sigma,p.start);
    Spectrum spec(g,surface,p.wall);
    Detector detector(g,spec);
    auto engine=make_vulkan(g,p.software);
    std::cout<<engine->device()<<"  "<<g.n<<" x "<<g.n<<"  H2 states "<<spec.modes.size()<<std::endl;
    need(fs::create_directories(p.output),"Could not create recording directory");
    Record rec(p,g,spec,surface);
    double max_test=0.,back=0.;
    engine->load(start);
    Field current=engine->state();
    need(distance(start,current)<1.e-11,"Launch failed");
    for(int i=0;i<p.frames();i++) {
        int step=i*p.stride();
        rec.sample(step,g,detector,current);
        if(i+1==p.frames())break;
        int advance=p.stride();
        if(p.verify && (i==0 || i==p.frames()/2)) {
            int m=std::min(advance,3);
            engine->steps(m);
            reference(current,g,m);
            double diff=distance(current,engine->state());
            std::cout<<"Independent CPU steps at "<<step*g.dt<<" fs  L2 "<<diff<<std::endl;
            need(diff<5.e-10,"CPU and GPU differ");
            max_test=std::max(max_test,diff);
            advance-=m;
        }
        engine->steps(advance);
        current=engine->state();
    }
    if(p.reverse) {
        for(auto &z:current) z=std::conj(z);
        engine->load(current);
        std::cout<<"Time reversal..."<<std::endl;
        engine->steps(p.per_fs*p.time);
        current=engine->state();
        for(auto &z:current)z=std::conj(z);
        back=distance(start,current);
        need(back<1.e-9,"Failed time reversal");
    }
    rec.close();
    auto report=csv(p.output/"checks.csv","max_edge,max_wall,max_norm_error,initial_E_eV,max_dE_eV,P12,P23,checked,max_test_L2,reversed,reverse_L2");
    report<<rec.peak_edge<<','<<rec.peak_wall<<','<<rec.peak_norm<<','<<rec.e0<<','<<rec.peak_dE<<','
        <<rec.final.left.bound<<','<<rec.final.right.bound<<','<<int(p.verify)<<','<<max_test
        <<','<<int(p.reverse)<<','<<back<<'\n';
    report.close();
    if(rec.peak_edge>1.e-6)
        std::cout<<"Boundary warning. Rerun with a larger grid or shorter time before interpreting the result.\n";
    std::cout<<std::setprecision(10)
        <<"P12 "<<rec.final.left.bound<<"  P23 "<<rec.final.right.bound
        <<"  rest "<<1.-rec.final.left.bound-rec.final.right.bound<<'\n'
        <<"Peak edge "<<rec.peak_edge<<"  |dE| "<<rec.peak_dE<<" eV  reverse L2 "<<back
        <<"  "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<<" seconds\n";
}
}

int main(int argc,char **argv)try {
    if(argc==1 || std::string_view(argv[1])=="--help"){
        std::cout<<wave::usage;
        return 0;
    }
    if(std::string_view(argv[1])=="--check-fft"){
        wave::need(argc==2 || (argc==3 && std::string_view(argv[2])=="--software"),wave::usage);
        wave::selftest(argc==3);
        return 0;
    }
    wave::run(wave::parse(argc,argv));
    return 0;
} catch(const std::exception &e) {
    std::cerr<<"axiom-wave   "<<e.what()<<'\n';
    return 1;
}
