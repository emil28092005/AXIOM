#include "motion.hpp"
#include <cstring>
namespace ax {
namespace {
constexpr char tag[] = "AXMB0001";
u32 check(std::span<const uint8_t> bytes) {
    static constexpr auto table = [] {
        std::array<u32, 256> t{};
        for (u32 i = 0; i < 256; ++i) {
            u32 x = i;
            for (int k = 0; k < 8; k++)
                x = (x >> 1) ^ ((x & 1) ? 0xedb88320 : 0);
            t[i] = x;
        }
        return t;
    }();
    u32 c = ~0u;
    for (auto b : bytes)
        c = (c >> 8) ^ table[(c ^ b) & 255];
    return ~c;
}
struct Writer {
    std::vector<uint8_t> data;
    void word(u32 x) {
        for (unsigned i = 0; i < 4; i++)
            data.push_back(uint8_t(x >> (8 * i)));
    }
    void integer(u64 x) {
        word(u32(x));
        word(u32(x >> 32));
    }
    void real(double x) { integer(std::bit_cast<u64>(x)); }
    void vec(Vec p) {
        real(p.x);
        real(p.y);
        real(p.z);
    }
};
struct Reader {
    std::span<const uint8_t> data;
    u32 word() {
        require(data.size() >= 4, "Truncated save", AX_BAD_SAVE);
        u32 x = 0;
        for (unsigned i = 0; i < 4; i++)
            x |= u32(data[i]) << (8 * i);
        data = data.subspan(4);
        return x;
    }
    u64 integer() {
        u64 x = word();
        return x | (u64(word()) << 32);
    }
    double real() {
        double d = std::bit_cast<double>(integer());
        require(std::isfinite(d) && std::abs(d) < 1.e30, "Non-finite or excessive value", AX_BAD_SAVE);
        return d;
    }
    Vec vec() { return {real(), real(), real()}; }
};
} // namespace
std::vector<uint8_t> World::save() const {
    Writer w;
    w.data.reserve(144 + 52 * count());
    for (int k = 0; k < 8; k++)
        w.data.push_back(tag[k]);
    auto &c = config;
    w.word(c.material);
    w.word(c.boundary);
    w.word(c.layout);
    w.word(count());
    w.integer(c.seed);
    w.real(c.box);
    w.real(c.temperature);
    w.real(c.tau);
    w.real(c.step);
    w.real(c.mass);
    w.word(nextId);
    w.integer(rng.state);
    w.integer(steps);
    w.real(time);
    w.real(heat);
    w.real(work);
    for (u32 i = 0; i < count(); i++) {
        w.word(id[i]);
        w.vec(x[i]);
        w.vec(v[i]);
    }
    w.word(check(w.data));
    return std::move(w.data);
}
World World::load(std::span<const uint8_t> bytes) {
    require(bytes.size() >= 120 && bytes.size() <= 120 + 52 * AX_MAX_COUNT &&
                std::memcmp(bytes.data(), tag, 8) == 0,
            "Not an AXIOM matter file", AX_BAD_SAVE);
    require(check(bytes.first(bytes.size() - 4)) == Reader{bytes.last(4)}.word(), "Save checksum mismatch",
            AX_BAD_SAVE);
    Reader r{bytes.subspan(8, bytes.size() - 12)};
    World s;
    auto &c = s.config;
    c.material = r.word();
    c.boundary = r.word();
    c.layout = r.word();
    c.count = r.word();
    c.seed = r.integer();
    c.box = r.real();
    c.temperature = r.real();
    c.tau = r.real();
    c.step = r.real();
    c.mass = r.real();
    s.nextId = r.word();
    s.rng.state = r.integer();
    s.steps = r.integer();
    s.time = r.real();
    s.heat = r.real();
    s.work = r.real();
    require(c.count <= AX_MAX_COUNT && r.data.size() == 52 * c.count && s.nextId > 0 && s.time >= 0 &&
                s.time <= 1.e21 && s.steps < UINT64_MAX,
            "Malformed save", AX_BAD_SAVE);
    try {
        validate(c);
        u32 last = 0;
        for (u32 i = 0; i < c.count; ++i) {
            u32 id = r.word();
            Vec p = r.vec(), u = r.vec();
            require(id > last && id < s.nextId && extent(p) <= c.box * .5 && norm(u) <= 1.,
                    "Invalid site in save", AX_BAD_SAVE);
            s.x.push_back(p);
            s.v.push_back(u);
            s.id.push_back(id);
            last = id;
        }
        s.force();
    } catch (const Fault &e) {
        throw Fault(AX_BAD_SAVE, e.what());
    }
    return s;
}
} // namespace ax

namespace ax {
namespace {
constexpr char quantumTag[] = "AXQH0001";
}
std::vector<uint8_t> Cryo::save() const {
    Writer w;
    w.data.reserve(saveSize());
    for (int i = 0; i < 8; i++)
        w.data.push_back(quantumTag[i]);
    w.integer(seed);
    w.integer(rng.state);
    w.word(P);
    w.word(lattice);
    w.real(rho);
    w.real(T);
    for (auto count : {sweeps, moves, accepted, bridges, rebuilt})
        w.integer(count);
    for (auto id : proton)
        w.word(id);
    for (auto id : electron)
        w.word(id);
    for (int i = 0; i < N; ++i)
        for (int b = 0; b < P; ++b)
            w.vec(x[b][i]);
    w.word(check(w.data));
    require(w.data.size() == saveSize(), "Invalid path storage layout", AX_ERROR);
    return std::move(w.data);
}
Cryo Cryo::load(std::span<const uint8_t> bytes) {
    require(bytes.size() >= 604 && bytes.size() <= 604 + 768 * AX_MAX_BEADS &&
                !std::memcmp(bytes.data(), quantumTag, 8),
            "Not an AXIOM quantum sample", AX_BAD_SAVE);
    require(check(bytes.first(bytes.size() - 4)) == Reader{bytes.last(4)}.word(), "Quantum sample checksum",
            AX_BAD_SAVE);
    Reader r{bytes.subspan(8, bytes.size() - 12)};
    u64 seed = r.integer(), random = r.integer();
    u32 p = r.word(), layout = r.word();
    double rho = r.real(), T = r.real();
    require(p <= AX_MAX_BEADS && layout <= 1 && bytes.size() == 604 + 768 * p, "Inconsistent path count",
            AX_BAD_SAVE);
    try {
        Cryo q({p, 1, seed, rho, T});
        q.lattice = layout;
        q.rng.state = random;
        q.sweeps = r.integer();
        q.moves = r.integer();
        q.accepted = r.integer();
        q.bridges = r.integer();
        q.rebuilt = r.integer();
        require(q.sweeps < 1000000000000ULL && q.moves == q.sweeps * N && q.accepted <= q.moves &&
                    q.rebuilt <= q.bridges && q.bridges <= q.moves * (p / 2),
                "Invalid sampling counters");
        auto labels = [&](auto &ids) {
            std::array<bool, 65> seen{};
            for (int j = 0; j < 2 * N; ++j) {
                u32 id = r.word();
                ids[j] = id;
                if (id) {
                    require(id <= 64 && (id - 1) / 8 == unsigned(j) / 8 && !seen[id], "Invalid path lineage");
                    seen[id] = true;
                }
            }
            auto n = std::count(seen.begin(), seen.end(), true);
            require(n == 0 || n == 2 * N, "Incomplete source labels");
        };
        labels(q.proton);
        labels(q.electron);
        require(q.proton.front() || !q.electron.front(), "Missing nuclei");
        for (int i = 0; i < N; ++i) {
            for (u32 b = 0; b < p; ++b) {
                Vec v = r.vec();
                require(extent(v) < 10 * q.L, "Invalid path point");
                q.x[b][i] = v;
                for (int j = 0; j < i; ++j) {
                    double energy = q.pair(v - q.x[b][j]);
                    require(energy < 1.e10, "Overlapping path points");
                    q.cache[b][i][j] = q.cache[b][j][i] = energy;
                }
            }
            require(extent(q.centre(i)) <= q.L, "Path centre outside cell");
        }
        return q;
    } catch (const Fault &e) {
        throw Fault(AX_BAD_SAVE, e.what());
    }
}
} // namespace ax
namespace ax {
namespace {
constexpr char motionTag[] = "AXKH0001";
}
std::vector<uint8_t> Motion::save() const {
    Writer w;
    w.data.reserve(saveSize());
    for (int k = 0; k < 8; ++k)
        w.data.push_back(motionTag[k]);
    w.integer(s.steps);
    for (double value : {s.time, s.box, s.heat, s.work})
        w.real(value);
    for (auto id : s.proton)
        w.word(id);
    for (auto id : s.electron)
        w.word(id);
    for (auto x : s.position)
        w.vec(x);
    for (auto v : s.velocity)
        w.vec(v);
    w.word(check(w.data));
    require(w.data.size() == saveSize(), "Invalid motion storage layout", AX_ERROR);
    return std::move(w.data);
}

Motion Motion::load(std::span<const uint8_t> bytes) {
    require(bytes.size() == saveSize() && !std::memcmp(bytes.data(), motionTag, 8),
            "Not an AXIOM molecular trajectory", AX_BAD_SAVE);
    require(check(bytes.first(bytes.size() - 4)) == Reader{bytes.last(4)}.word(), "Motion checksum",
            AX_BAD_SAVE);
    Reader r{bytes.subspan(8, bytes.size() - 12)};
    Motion state;
    auto &s = state.s;
    s.steps = r.integer();
    s.time = r.real();
    require(s.steps <= 1000000000000ULL && s.time >= 0 && s.time <= s.steps * .501, "Invalid clock",
            AX_BAD_SAVE);
    const double L = r.real();
    require(between(L, 9.79, 32.), "Invalid box", AX_BAD_SAVE);
    state.period(L);
    s.heat = r.real();
    s.work = r.real();
    auto ids = [&](auto &labels) {
        bool seen[65]{};
        int count = 0;
        for (int i = 0; i < 64; ++i) {
            u32 id = r.word();
            if (id) {
                require(id <= 64 && (id - 1) / 8 == unsigned(i) / 8 && !seen[id], "Bad motion labels",
                        AX_BAD_SAVE);
                seen[id] = true;
                ++count;
            }
            labels[i] = id;
        }
        require(count == 0 || count == 64, "Incomplete motion labels", AX_BAD_SAVE);
    };
    ids(s.proton);
    ids(s.electron);
    require(s.proton[0] || !s.electron[0], "Missing proton labels", AX_BAD_SAVE);
    for (auto &x : s.position) {
        x = r.vec();
        require(extent(x) <= L * .5 + 1.e-11, "Bad motion position", AX_BAD_SAVE);
    }
    for (auto &v : s.velocity) {
        v = r.vec();
        require(norm(v) <= 10, "Excessive molecular velocity", AX_BAD_SAVE);
    }
    try {
        state.force();
    } catch (const Fault &e) {
        throw Fault(AX_BAD_SAVE, e.what());
    }
    return state;
}
} // namespace ax
