#include "command.hpp"
#include "history.hpp"
#include "para.hpp"
#include <iostream>

namespace layers {
namespace {
void near(double a, double b, double tol, const char *why) {
    if (!(std::abs(a - b) <= tol)) {
        std::cerr << why << "   " << std::setprecision(17) << a << " vs " << b << "\n";
        throw std::runtime_error(why);
    }
}
template <class F> void reject(F fn) {
    try {
        fn();
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error("Invalid state accepted");
}
void geometry() {
    Vec L = dimensions(.0315);
    near(volume(L), 96 / .0315, 1.e-10, "Number density");
    for (std::string code : {"ABABAB", "ABCABC", "ACABAB", "ABCACB"}) {
        int n = 0;
        for (int i = 0; i < 6; i++)
            n += code[(i + 5) % 6] == code[(i + 1) % 6];
        auto r = reference(L, code);
        for (int attempt = 0; attempt < 3; attempt++) {
            auto a = analyze(L, r);
            Lattice g(L, r);
            require(a.hex == n && a.cubic == 6 - n && g.hcp == 16 * n && g.fcc == 96 - g.hcp,
                    "Stack and local topology");
            near(a.axial, 1., 1.e-12, "Lattice strength");
            near(scatter(L, r, {0, 0, 6}), 1., 1.e-12, "Stacking peak");
            near(scatter(L, r, {0, 0, 1}), 0., 1.e-12, "Forbidden peak");
            near(scan(L, r).front().intensity, 1., 1.e-12, "Scan peak");
            near(g.gap, (std::sqrt(2.) - 1) * L.x / 4., 1.e-10, "First shell gap");
            for (int i = 0; i < count; i++)
                r[i] += Vec{.37 + L.x * (i % 3), -2 * L.y - .15, 1.312 - L.z * (i % 4)};
            std::reverse(r.begin(), r.end());
        }
    }
    reject([&] { (void)reference(L, "ABABAA"); });
    reject([] { (void)Cell({9.9, 10., 11.}); });
}

void potential() {
    Random random{57};
    double maxErr = 0.;
    for (double rho : {.018, .0315, .045}) {
        Vec L = dimensions(rho);
        Cell cell(L);
        for (int n = 0; n < 6000; n++) {
            Vec d = product(random.cube(), L);
            if (length2(d) < sq(2.))
                continue;
            Vec g{};
            double x = cell.pair<true>(d, &g), all = 0.;
            bool smooth = true;
            for (int u = -1; u <= 1; u++)
                for (int v = -1; v <= 1; v++)
                    for (int w = -1; w <= 1; w++) {
                        double r = norm(d + Vec{u * L.x, v * L.y, w * L.z});
                        if (r < range)
                            all += potentialSG(r) - potentialSG(range);
                        if (std::abs(r - range) < 1.e-4)
                            smooth = false;
                    }
            near(x, all, 1.e-9, "Pair sum vs 27 images");
            near(x, cell.pair(d + Vec{-2 * L.x, 3 * L.y, -L.z}), 3.e-9, "Periodicity");
            if (!smooth)
                continue;
            const double h = 2.e-6;
            Vec a = random.cube();
            double finite = (cell.pair(d + a * h) - cell.pair(d - a * h)) / (2 * h);
            double diff = std::abs(finite - dot(a, g)) / (1 + norm(g));
            maxErr = std::max(maxErr, diff);
        }
    }
    near(maxErr, 0, 4.e-8, "Pair force");
    std::cout << "3 densities, 27-image reference and gradients   " << maxErr << "\n";
}
void classical() {
    Cell cell(dimensions(.041));
    auto x = reference(cell.L, "ABABAB");
    Chain chain(cell, x, 1, 9., 31);
    double start = chain.energy();
    Vec offset{.025, -.03, 0};
    auto forward = trial(chain, 0., .1, offset, 1.e-50);
    require(forward.accepted && forward.affected == 16, "Slab move");
    near((chain.energy() - start) * count, forward.delta, 1.e-8, "Energy change");
    auto reverse = trial(chain, 0., .1, offset * (-1.), 1.e-50);
    require(reverse.accepted && reverse.affected == forward.affected, "Reverse move");
    near(reverse.delta, -forward.delta, 1.e-8, "Detailed balance");
    near(chain.energy(), start, 1.e-10, "Reverse energy");
    require(!trial(chain, 0., .1, {1.0, 1.0, 0}, .9999999).accepted, "High-energy trial");
    reject([&] { (void)trial(chain, 0., .1, {1., 0., 1.}, .5); });
    chain.amplitudeK = 12;
    reject([&] { (void)glide(chain); });
    reject([&] { chain.isobaric(.101325); });
    chain.amplitudeK = 0;
    for (int k = 0; k < 200; k++) {
        chain.sweep();
        glide(chain);
    }
    near(chain.energy() * count, cell.energy(chain.centres()), 1.e-8, "Trial energy cache");
    require(chain.accepted > 0 && chain.accepted < chain.moves, "Acceptance counters");
}

void pressure(const fs::path &dir) {
    Cell cell(dimensions(.027));
    auto x = reference(cell.L, "ACBACB");
    Chain a(cell, x, 16, 21., 3817);
    for (int k = 0; k < 20; k++)
        a.sweep();
    double rho = cell.density * 1.003;
    double f = a.logVolume(rho, .101325);
    Cell next(cell.L * std::cbrt(cell.density / rho));
    Chain b(next, a.proposed.front(), 16, a.T, 42);
    b.positions = a.proposed;
    b.reset();
    near(a.radius(), b.radius(), 1.e-12, "Barostat changed size of paths");
    double r = b.logVolume(cell.density, .101325);
    near(f, -r, 1.e-8, "Reverse volume trial");
    double d = volume(next.L) / volume(cell.L);
    const double analytical =
        (count + 1.) * std::log(d) -
        ((b.energy() - a.energy()) * count + .101325 * (volume(next.L) - volume(cell.L)) / 13.80649) / a.T;
    near(f, analytical, 1.e-8, "NPT ratio");
    auto before = a.positions;
    a.refine();
    require(a.beads() == 32 && a.moves == 0, "Refinement counters");
    for (int p = 0; p < 16; p++)
        for (int j = 0; j < count; j++)
            near(norm(a.positions[p * 2][j] - before[p][j]), 0., 0., "Lost even slices");
    a.refine();
    a.prepare(12.);
    reject([&] { (void)glide(a); });
    for (int i = 0; i < 6; i++)
        a.isobaric(.101325);
    auto file = dir / "test.axp";
    Checkpoint cp;
    cp.save(file, P12, a);
    int s = -1;
    auto c = cp.restore(file, s);
    require(s == P12 && c.rng.state == a.rng.state, "Lost random stream");
    for (int i = 0; i < 9; i++) {
        c.isobaric(.101325);
        a.isobaric(.101325);
    }
    cp.save(file, P12, c);
    auto data = readSmall(file);
    cp.save(file, P12, a);
    require(data == readSmall(file), "Resumed sampler diverged");
    data[101] ^= 4;
    atomic(file, data);
    reject([&] { cp.restore(file, s); });
    atomic(file, data.substr(0, 104));
    reject([&] { cp.restore(file, s); });
    std::cout << "64 slices, log-volume ratios, checkpoint restart and corruption OK\n";
}
void origins() {
    auto input = sources(0);
    auto batch = combine(input);
    input[1] = input[0];
    reject([&] { (void)combine(input); });
    for (auto ids : {batch.proton, batch.electron}) {
        std::sort(ids.begin(), ids.end());
        for (unsigned j = 0; j < ids.size(); ++j)
            require(ids[j] == j + 1, "Duplicate particle");
    }
    Press a(batch);
    auto p = a.drift();
    double E = a.balance();
    for (int i = 0; i < 200; i++)
        a.step(.25);
    for (auto &v : a.v)
        v = v * (-1.);
    for (int i = 0; i < 200; i++)
        a.step(.25);
    near(norm(a.drift() + p), 0., 1.e-12, "COM momentum");
    near(a.balance(), E, 1.e-10, "Time reversal energy");
    for (int i = 0; i < count; i++)
        near(norm(image(a.r[i] - batch.r[i], batch.L)), 0., 1.e-9, "Velocity Verlet reversal");
    std::cout << "192 parent labels and isolated trajectory reversal OK\n";
}
void smoke() {
    auto tmp = fs::temp_directory_path() / ("ax-layers-" + std::to_string(randomSeed()));
    require(fs::create_directory(tmp), "Cannot create temporary folder");
    struct Cleanup {
        fs::path dir;
        ~Cleanup() {
            std::error_code e;
            fs::remove_all(dir, e);
        }
    } cleanup{tmp};
    Lock a(tmp);
    reject([&] { Lock b(tmp); });
    reject([&] {
        Plan p;
        p.glide = 90;
        p.validate();
    });
    Plan p{};
    p.glide = 48;
    putPlan(tmp, p);
    require(getPlan(tmp).glide == 48, "Plan lost glide setting");
    geometry();
    potential();
    classical();
    pressure(tmp);
    origins();
}
} // namespace
} // namespace layers
int main() {
    try {
        layers::smoke();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "Test failure   " << e.what() << "\n";
        return 1;
    }
}
