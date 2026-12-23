#pragma once
#include "order.hpp"
#include "path.hpp"
#include "press.hpp"
#include <iomanip>
#include <sstream>
#include <cstdio>
#include <cstring>
#include <zlib.h>

namespace layers {
enum Stage { Feed, Search, Quench, Quantum, Hot, P12, P6, P4, Stages };
constexpr const char *names[] = {"motion", "search", "quench", "quantum", "hot", "12K", "6K", "4K"};
constexpr std::array<int, Stages> totals{6500, 12000, 600, 1000, 900, 200, 400, 1400};
constexpr std::array<int, Stages> slicesAt{1, 1, 1, 16, 16, 64, 128, 256};
constexpr std::array<double, Stages> bathAt{0, 0, 9, 21, 60, 12, 6, 4.2};
struct Plan {
    u64 seed = 34;
    double density = .041, temperature = 48, field = 12;
    int group = 0;
    u64 quantumSeed = 1024182;
    int glide = 0;
    bool driven = false;
    void validate() const {
        require(seed > 0 && seed <= 9007199254740991ULL, "Use an integer seed in 1..9007199254740991");
        require(between(density, .030, .045), "Use density .030.. .045");
        require(between(temperature, 15., 80.) && between(field, 0., 96.),
                "Use bath 15..80 K and field 0..96 K");
        require(quantumSeed >= 1 && quantumSeed <= 9007199254740991ULL, "Invalid quantum stream");
        require(glide >= 0 && glide <= 64, "Use 0..64 collective trials per sweep");
        require(group >= 0 && group <= 4, "Unknown source group");
    }
};
constexpr const char *groups[4][3] = {{"978398447", "1429693946", "2462500923"},
                                      {"3783324328", "4113386308", "1160628010"},
                                      {"861268195", "4220682257", "2248803815"},
                                      {"2334867332", "1835274844", "487145338"}};
inline void atomic(const fs::path &path, const std::string &data) {
    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary);
        out.write(data.data(), std::streamsize(data.size()));
        out.close();
        require(bool(out), "Cannot save experiment files");
    }
    fs::rename(tmp, path);
}
inline std::string readSmall(const fs::path &file, size_t limit = 1024 * 1024) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    require(bool(in), "Missing experiment file");
    std::streamoff n = in.tellg();
    require(n > 0 && uint64_t(n) <= limit, "Unexpected file size");
    std::string data(static_cast<size_t>(n), '\0');
    in.seekg(0);
    in.read(data.data(), n);
    require(bool(in), "Incomplete file");
    return data;
}
inline void putPlan(const fs::path &root, Plan p) {
    p.validate();
    std::ostringstream s;
    s << std::setprecision(17) << "AX-LAYERS-1 " << p.seed << ' ' << p.density << ' ' << p.temperature
      << ' ' << p.field << ' ' << p.group << ' ' << p.quantumSeed << ' ' << p.glide;
    if (p.driven)
        s << " drive";
    s << '\n';
    atomic(root / "plan.txt", s.str());
}
inline Plan getPlan(const fs::path &root) {
    std::istringstream s(readSmall(root / "plan.txt", 512));
    std::string tag;
    Plan p;
    s >> tag >> p.seed >> p.density >> p.temperature >> p.field >> p.group >> p.quantumSeed >> p.glide;
    require(s && tag == "AX-LAYERS-1", "Invalid layer experiment");
    s >> std::ws;
    if (!s.eof()) {
        std::string option;
        s >> option;
        require(s && option == "drive", "Invalid plan option");
        p.driven = true;
        s >> std::ws;
        require(s.eof(), "Unexpected plan data");
    }
    p.validate();
    return p;
}

struct Frame {
    int stage = 0, index = 0, P = 1;
    double T = 0, field = 0, U = 0, K = 0, radius = 0;
    Vec L{};
    Sites r{}, bead{};
    double heat = 0, work = 0, drift = 0, rate = 0;
};
inline Frame read(const Chain &q, int stage) {
    Frame f{};
    f.stage = stage;
    f.index = int(q.sweeps);
    f.P = q.beads();
    f.T = q.T;
    f.field = q.amplitudeK;
    f.U = q.energy();
    f.K = q.beads() > 1 ? q.kinetic() : 1.5 * q.T;
    f.radius = q.radius();
    f.L = q.box.L;
    f.r = q.centres();
    f.bead = q.positions[0];
    f.rate = q.trials ? double(q.changes) / q.trials : q.moves ? double(q.accepted) / q.moves : 0.;
    return f;
}
inline Frame read(const Press &p, double base) {
    Frame f{};
    f.index = int(p.time);
    f.T = p.temperature();
    f.L = p.box.L;
    f.r = f.bead = p.r;
    f.U = p.U / (kb * count);
    f.K = p.kinetic() / (kb * count);
    f.work = p.work;
    f.heat = p.heat;
    f.drift = p.balance() - base;
    return f;
}
inline void vectorOut(std::ostream &out, Vec v) {
    out << v.x << ' ' << v.y << ' ' << v.z;
}
inline void vectorIn(std::istream &in, Vec &v) {
    in >> v.x >> v.y >> v.z;
}
inline std::string key(int stage, int block) {
    char label[32];
    std::snprintf(label, sizeof(label), "%02d-%04d", stage, block);
    return label;
}
struct Record {
    std::ostringstream log, xyz;
    int samples = 0;
    Record() {
        log << std::setprecision(17);
        xyz << std::setprecision(12);
    }
    void add(const Frame &f) {
        auto v = analyze(f.L, f.r);
        auto p = scan(f.L, f.r).front();
        Lattice a(f.L, f.r);
        log << names[f.stage] << ',' << f.index << ',' << f.P << ',' << f.T << ',' << f.field << ','
            << f.L.x << ',' << f.L.y << ',' << f.L.z << ',' << volume(f.L) << ',' << f.U << ',' << f.K
            << ',' << f.radius << ',' << f.heat << ',' << f.work << ',' << f.drift << ',' << f.rate << ','
            << a.fcc << ',' << a.hcp << ',' << a.gap << ',' << p.h[0] << ',' << p.h[1] << ',' << p.h[2]
            << ',' << p.intensity << ',' << v.axial << ',' << v.planar << ',' << v.pattern << '\n';
        xyz << count << "\nLattice=\"" << f.L.x << " 0 0 0 " << f.L.y << " 0 0 0 " << f.L.z
            << "\" Properties=species:S:1:pos:R:3:slice0:R:3:id:I:1 pbc=\"T T T\" step=" << f.index
            << " stage=" << names[f.stage] << " T=" << f.T << " slices=" << f.P << '\n';
        for (int i = 0; i < count; i++) {
            xyz << "X ";
            vectorOut(xyz, f.r[i]);
            xyz << ' ';
            vectorOut(xyz, f.bead[i]);
            xyz << ' ' << i + 1 << '\n';
        }
        ++samples;
    }
    void flush(const fs::path &root, int stage, int block) {
        const auto label = key(stage, block);
        atomic(root / "frames" / (label + ".xyz"), xyz.str());
        atomic(root / "frames" / (label + ".csv"), log.str());
    }
};
constexpr const char *header =
    "stage,index,slices,temperature_K,field_K,x_A,y_A,z_A,volume_A3,potential_K,kinetic_K,radius_A,heat_eV,"
    "work_eV,drift_eV,acceptance,fcc,hcp,gap_A,h,k,l,intensity,axial,planar,sequence\n";

struct Checkpoint {
    static_assert(std::endian::native == std::endian::little && sizeof(Vec) == 24 &&
                  sizeof(Sites) == count * 24);
    std::string data;
    size_t cursor = 8;
    template <class T> void put(T v) { data.append(reinterpret_cast<const char *>(&v), sizeof(T)); }
    template <class T> T get() {
        T v;
        require(cursor + sizeof(T) <= data.size(), "Truncated path snapshot");
        std::memcpy(&v, data.data() + cursor, sizeof(T));
        cursor += sizeof(T);
        return v;
    }
    u32 checksum(size_t n) const {
        return u32(crc32(0, reinterpret_cast<const Bytef *>(data.data()), uInt(n)));
    }
    void save(const fs::path &path, int stage, const Chain &q) {
        data = "AXPH0001";
        put(u32(stage));
        put(u32(q.beads()));
        put(q.rng.state);
        put(q.box.L);
        put(q.T);
        for (auto n :
             {q.sweeps, q.moves, q.accepted, q.bridges, q.replaced, q.trials, q.changes, q.limited})
            put(n);
        data.append(reinterpret_cast<const char *>(q.positions.data()), q.positions.size() * sizeof(Sites));
        put(checksum(data.size()));
        atomic(path, data);
    }
    Chain restore(const fs::path &path, int &stage) {
        data = readSmall(path);
        cursor = 8;
        require(data.size() > 124 && data.substr(0, 8) == "AXPH0001", "Invalid AXP path snapshot");
        u32 check = 0;
        std::memcpy(&check, data.data() + data.size() - 4, 4);
        require(checksum(data.size() - 4) == check, "Corrupt AXP path snapshot");
        stage = int(get<u32>());
        auto P = get<u32>();
        require(stage >= Search && stage < Stages && P == unsigned(slicesAt[stage]) &&
                    data.size() == 124 + sizeof(Sites) * P,
                "Inconsistent path count");
        auto state = get<u64>();
        auto L = get<Vec>();
        double t = get<double>();
        std::array<u64, 8> counts{};
        for (auto &n : counts)
            n = get<u64>();
        require((stage == Search ? between(t, 15., 80.) : t == bathAt[stage]) &&
                    counts[5] == (stage >= P12 ? counts[0] : 0),
                "Inconsistent path state");
        require(counts[0] <= u64(totals[stage]) && counts[1] == counts[0] * count &&
                    counts[2] <= counts[1] && counts[4] <= counts[3] && counts[3] <= counts[1] * P &&
                    counts[5] <= counts[0] && counts[6] <= counts[5] && counts[7] <= counts[5] - counts[6],
                "Invalid path counters");
        Cell cell(L);
        std::vector<Sites> r(P);
        std::memcpy(r.data(), data.data() + cursor, P * sizeof(Sites));
        for (auto &b : r)
            for (auto x : b)
                require(finite(x) && extent(x) <= 100., "Invalid path position");
        Chain q(cell, r.front(), int(P), t, state);
        q.positions.swap(r);
        q.reset();
        q.sweeps = counts[0];
        q.moves = counts[1];
        q.accepted = counts[2];
        q.bridges = counts[3];
        q.replaced = counts[4];
        q.trials = counts[5];
        q.changes = counts[6];
        q.limited = counts[7];
        return q;
    }
};
} // namespace layers
