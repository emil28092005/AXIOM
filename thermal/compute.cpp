#include "thermo.hpp"
#include <charconv>
#include <iostream>

namespace calor {
template <class T> T number(const char *text) {
    auto last = text + std::strlen(text);
    T n{};
    auto [end, error] = std::from_chars(text, last, n);
    require(end == last && error == std::errc{}, "Invalid number");
    return n;
}
struct Parameters {
    fs::path file, out;
    double t, rho;
    int P, warm, samples;
    u64 seed;
    bool watch;
};
struct Journal {
    std::ostringstream data;
    Checkpoint poses;
    Radial profile;
    Registry labels;
    u32 frames = 0;
    Journal(const Chain &q, const Parameters &args) : labels(q.box.L, q.centres()) {
        auto &v = poses;
        v.data = "AXTV0001";
        v.put(u32(count));
        v.put(u32(q.beads()));
        v.put(q.box.L);
        v.put(q.T);
        v.put(args.seed);
        v.put(u32(args.warm));
        v.put(u32(args.samples));
        data << std::setprecision(17)
             << "sweep,measured,K_virial_K,K_thermo_K,U_K,gyration_A2,site_A2,centroid_max_A,outside,"
                "I006_centroids,I006_slices,first_shell_max,h,k,l,hcp,fcc,pattern,accept_shift,accept_"
                "bridge\n";
    }
    void add(const Chain &q, bool measuring) {
        const auto L = q.box.L;
        auto c = q.centres();
        const Lattice order(L, c);
        const auto stacking = analyze(L, c);
        const auto peak = scan(L, c).front();
        const double g2 = sq(q.radius());
        double I = 0;
        for (auto &row : q.positions)
            I += scatter(L, row, {0, 0, 6}) / q.beads();
        data << q.sweeps << ',' << int(measuring) << ',' << q.kinetic() << ',' << thermodynamic(q) << ','
             << q.energy() << ',' << g2 << ',';
        if (labels.valid) {
            auto d = labels.measure(L, c);
            data << g2 + d.squared << ',' << d.maximum << ',' << d.outside;
        } else
            data << ",,";
        data << ',' << stacking.axial << ',' << I << ',' << peak.intensity << ',' << peak.h[0] << ','
             << peak.h[1] << ',' << peak.h[2] << ',' << order.hcp << ',' << order.fcc << ','
             << stacking.pattern << ',' << double(q.accepted) / std::max<u64>(1, q.moves) << ','
             << double(q.replaced) / std::max<u64>(1, q.bridges) << '\n';
        poses.put(u32(q.sweeps));
        for (auto row : std::array<const Sites *, 2>{&c, &q.positions.front()})
            for (auto r : *row) {
                poses.put(float(r.x));
                poses.put(float(r.y));
                poses.put(float(r.z));
            }
        if (measuring)
            profile.sample(q);
        ++frames;
    }
    // Atomic single-frame handoff. Never expose a half-written stream.
    void notify(const fs::path &directory) const {
        constexpr size_t header = 64;
        constexpr size_t pose = 4 + 24 * count;
        const auto all = data.view();
        auto start = all.rfind('\n', all.size() - 2);
        require(start != std::string_view::npos && poses.data.size() >= header + pose,
                "Invalid live sample");
        Checkpoint frame;
        frame.data = "AXTK0001";
        frame.data.append(poses.data, 8, header - 8);
        frame.data.append(poses.data, poses.data.size() - pose, pose);
        frame.data += all.substr(start + 1);
        frame.put(frame.checksum(frame.data.size()));
        atomic(directory / "monitor.axt", frame.data);
    }
    void publish(const Chain &q, const Parameters &args) {
        require(frames == u32(1 + (args.warm + args.samples) / 10), "Wrong frame count");
        Checkpoint paths;
        paths.data = "AXTP0001";
        paths.put(u32(count));
        paths.put(u32(q.beads()));
        paths.put(q.box.L);
        paths.put(q.T);
        paths.put(args.seed);
        paths.put(u32(args.warm));
        paths.put(u32(args.samples));
        for (const Sites &r : q.positions)
            paths.put(r);
        paths.put(paths.checksum(paths.data.size()));
        poses.put(poses.checksum(poses.data.size()));
        atomic(args.out / "last.axt", paths.data);
        atomic(args.out / "frames.axtv", poses.data);
        atomic(args.out / "radial.csv", profile.csv(q));
        atomic(args.out / "run.csv", data.str());
    }
};
// A paused run is immutable. Continuation always writes a fresh sibling.
// Serialise only the exact sampler state and accumulated observations. The
// pair cache is a pure function of the beads, so it is rebuilt on read.
struct Pause {
    Checkpoint stream;
    u32 sweep = 0, sourceCRC = 0;
    std::string prefix;
    static constexpr size_t header = 64, stride = 4 + count * 24;
    static void save(const Chain &q, const Journal &store, const Parameters &args, u32 crc) {
        Checkpoint out;
        out.data = "AXTR0001";
        out.data.append(store.poses.data, 8, header - 8);
        out.put(u32(q.sweeps));
        out.put(crc);
        out.put(args.rho);
        out.put(q.rng.state);
        out.put(q.accepted);
        out.put(q.bridges);
        out.put(q.replaced);
        out.put(store.profile.histogram);
        for (auto &row : q.positions)
            out.put(row);
        out.data.append(store.poses.data, header, std::string::npos);
        out.data += store.data.view();
        out.put(out.checksum(out.data.size()));
        atomic(args.out / "continue.axr", out.data);
    }
    Parameters load(const fs::path &path, const fs::path &out) {
        auto &s = stream;
        s.data = readSmall(path, 64000000);
        const size_t n = s.data.size();
        require(n > header + 4 && s.data.starts_with("AXTR0001"), "Invalid paused run");
        s.cursor = n - 4;
        require(s.get<u32>() == s.checksum(n - 4), "Corrupt paused run");
        s.data.resize(n - 4);
        s.cursor = 8;
        prefix = s.data.substr(8, header - 8);
        require(s.get<u32>() == count, "Invalid molecule count");
        auto p = s.get<u32>();
        require(p >= 16 && p <= 256 && std::has_single_bit(p), "Invalid grid");
        (void)s.get<Vec>();
        double t = s.get<double>();
        auto seed = s.get<u64>();
        auto warm = s.get<u32>(), samples = s.get<u32>();
        sweep = s.get<u32>();
        sourceCRC = s.get<u32>();
        double density = s.get<double>();
        require(warm <= 100000 && samples <= 100000 && sweep % 10 == 0 && sweep < warm + samples,
                "Invalid checkpoint time");
        return {path.parent_path() / "source.axp",
                out,
                t,
                density,
                int(p),
                int(warm),
                int(samples),
                seed,
                true};
    }
    void apply(Chain &q, Journal &store, const Parameters &args, u32 crc) {
        auto &s = stream;
        require(store.poses.data.substr(8) == prefix && sourceCRC == crc,
                "Checkpoint and source do not match");
        q.sweeps = sweep;
        q.moves = sweep * count;
        q.rng.state = s.get<u64>();
        q.accepted = s.get<u64>();
        q.bridges = s.get<u64>();
        q.replaced = s.get<u64>();
        require(q.accepted <= q.moves && q.replaced <= q.bridges && q.bridges <= q.moves * q.beads(),
                "Invalid sampler counters");
        auto &radial = store.profile;
        radial.frames = sweep > u32(args.warm) ? (sweep - args.warm) / 10 : 0;
        radial.histogram = s.get<decltype(radial.histogram)>();
        u64 left = radial.frames * Radial::probes * count * (count - 1) / 2;
        for (auto n : radial.histogram) {
            require(n <= left, "Invalid radial counts");
            left -= n;
        }
        for (auto &row : q.positions) {
            row = s.get<Sites>();
            for (auto p : row)
                require(finite(p) && extent(p) < 100., "Invalid bead in checkpoint");
        }
        q.reset();
        store.frames = 1 + sweep / 10;
        size_t body = stride * store.frames;
        require(s.cursor + body < s.data.size(), "Missing pose history");
        size_t start = s.cursor;
        for (u32 j = 0; j < store.frames; ++j) {
            require(s.get<u32>() == 10 * j, "Invalid time grid");
            for (int k = 0; k < count * 6; k++)
                require(std::abs(s.get<float>()) < 100, "Invalid position history");
        }
        store.poses.data.append(s.data, start, body);
        require(std::string_view(s.data).substr(s.cursor).starts_with(store.data.view()),
                "Bad measurement history");
        s.cursor += store.data.view().size();
        for (u32 j = 0; j < store.frames; ++j) {
            size_t end = s.data.find('\n', s.cursor);
            require(end != std::string::npos && end - s.cursor <= 560, "Bad history row");
            const auto row = std::string_view(s.data).substr(s.cursor, end - s.cursor);
            require(row.starts_with(std::to_string(j * 10) + (j * 10 > u32(args.warm) ? ",1," : ",0,")) &&
                        row.find_first_not_of("0123456789eE+-,.ABC") == std::string::npos &&
                        std::count(row.begin(), row.end(), ',') == 19,
                    "Bad measurement row");
            store.data << row << '\n';
            s.cursor = end + 1;
        }
        require(s.cursor == s.data.size(), "Trailing checkpoint data");
    }
};
void run(const Parameters &args, Pause *resume = nullptr) {
    require(args.warm >= 0 && args.warm <= 100000 && args.samples >= 10 && args.samples <= 100000 &&
                args.warm % 10 == 0 && args.samples % 10 == 0,
            "Sweeps must be multiples of 10, at most 100000");
    require(args.seed <= 9007199254740991ULL, "Seed outside 1..9007199254740991");
    int phase;
    Checkpoint sourceFile;
    const auto source = sourceFile.restore(args.file, phase);
    require((phase == P4 || phase == Hot) && source.sweeps == u64(totals[phase]),
            "Expected a complete 4K or hot run");
    auto q = prepare(source, args.t, args.rho, args.P, args.seed);
    Journal journal(q, args);
    u32 crc = sourceFile.checksum(sourceFile.data.size() - 4);
    if (resume)
        resume->apply(q, journal, args, crc);
    // A standalone AXP has no charge identifiers. Only carry a sibling
    // table from an AXIOM sample, never infer labels from molecule order.
    std::string parents;
    const auto index = args.file.parent_path() / "parents.csv";
    if (fs::is_regular_file(fs::symlink_status(index))) {
        parents = readSmall(index, 20000);
        const std::string_view header =
            "id,source,cell,seed,proton_a,proton_b,electron_a,electron_b\n";
        require(parents.starts_with(header) &&
                    parents.find_first_not_of("0123456789,\n", header.size()) == std::string::npos &&
                    std::count(parents.begin(), parents.end(), '\n') == count + 1,
                "Invalid parents.csv");
    }
    require(fs::create_directories(args.out), "Use a new output directory");
    if (!parents.empty())
        atomic(args.out / "parents.csv", parents);
    std::cout << "AXIOM   " << q.T << " K   " << q.beads() << " slices   init "
              << (journal.labels.valid ? "registered" : "unregistered") << "   "
              << journal.labels.initialError << std::endl;
    if (!resume)
        journal.add(q, false);
    if (args.watch) {
        atomic(args.out / "source.axp", sourceFile.data);
        Pause::save(q, journal, args, crc);
        journal.notify(args.out);
    }
    for (int i = int(q.sweeps) + 1; i <= args.warm + args.samples; ++i) {
        q.sweep();
        if (i % 10 == 0) {
            journal.add(q, i > args.warm);
            if (args.watch)
                journal.notify(args.out);
        }
        if (args.watch && i % 10 == 0 && i < args.warm + args.samples) {
            bool stop = fs::exists(args.out / "cancel");
            if (i % 100 == 0 || stop)
                Pause::save(q, journal, args, crc);
            if (stop) {
                atomic(args.out / "stopped", std::to_string(q.sweeps) + "\n");
                return;
            }
        }
        if (i % 100 == 0)
            std::cout << q.sweeps << ' ' << q.energy() << ' ' << analyze(q.box.L, q.centres()).axial
                      << std::endl;
    }
    journal.publish(q, args);
    if (args.watch)
        fs::remove(args.out / "continue.axr");
    std::cout << "Saved " << journal.frames << " frames. " << journal.profile.frames << " after warmup.\n";
}
} // namespace calor

int main(int argc, char **argv) {
    using namespace calor;
    try {
        if (argc == 4 && std::string_view(argv[1]) == "--resume") {
            Pause paused;
            auto p = paused.load(argv[2], argv[3]);
            run(p, &paused);
            return 0;
        }
        if (argc != 9 && !(argc == 10 && std::string_view(argv[9]) == "--watch")) {
            std::cerr
                << "axiom-thermal INPUT.axp NEW_DIR T_K density_A^-3 slices warmup sweeps seed [--watch]\n"
                << "axiom-thermal --resume PREVIOUS/continue.axr NEW_DIR\n";
            return argc == 2 && std::string(argv[1]) == "--help" ? 0 : 2;
        }
        run({argv[1], argv[2], number<double>(argv[3]), number<double>(argv[4]), number<int>(argv[5]),
             number<int>(argv[6]), number<int>(argv[7]), number<u64>(argv[8]), argc == 10});
    } catch (const std::exception &error) {
        std::cerr << "Thermal: " << error.what() << '\n';
        return 2;
    }
}
