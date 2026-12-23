#include "workshop.h"
#include "field.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <numeric>
#include <cstdio>
#include <numbers>

using namespace chem;
namespace {
void require(bool value, const char *msg) {
    if (!value)
        throw std::runtime_error(msg);
}
template <class F> void mustFail(F fn) {
    bool failed = false;
    try {
        fn();
    } catch (const std::exception &) {
        failed = true;
    }
    require(failed, "incorrect input accepted");
}
double minimum(Workshop &w) {
    auto u = w.surface.energy;
    w.relax();
    int steps = 0;
    while (w.busy()) {
        auto energy = w.surface.energy;
        w.advance();
        require(w.surface.energy <= energy + 1.e-10, "BFGS uphill");
        require(++steps < 351, "BFGS step limit");
    }
    require(w.surface.maxForce(w.atoms) < Minimizer::tolerance, "nonstationary");
    return w.surface.energy - u;
}
void singlePoints() {
    double maxError = 0, maxTorque = 0;
    for (int model : {1, 2}) {
        for (int type = 0; type < int(std::size(elements)); type++) {
            Atoms a = {{type}};
            auto r = evaluate(a, model);
            require(r.forces[0].norm() < 1.e-9 && std::abs(r.charges[0]) < 1e-9, "atom symmetry");
            require(std::abs(std::accumulate(r.occ.begin(), r.occ.end(), 0.) - a[0].valence()) < 1.e-7,
                    "atom electrons");
        }
        // Odd occupation and a two-plane Wiberg tensor.
        auto oh = evaluate(Atoms{{4}, {0, {.97, 0, 0}}}, model);
        require(oh.order(0, 1) > .45 && oh.order(0, 1) < 1.5, "OH order");
        for (int index : {0, 1, 3, 4, 5, 7, 8, 9}) {
            auto a = presets()[index].atoms;
            auto r = evaluate(a, model);
            require(std::abs(std::accumulate(r.charges.begin(), r.charges.end(), 0.)) < 1e-6,
                    "charge conservation");
            V net, torque;
            for (size_t j = 0; j < a.size(); ++j) {
                net = net + r.forces[j];
                torque = torque + a[j].r.cross(r.forces[j]);
                int k = (j + index) % 3;
                auto plus = a, minus = a;
                constexpr double h = .0001;
                plus[j].r[k] += h;
                minus[j].r[k] -= h;
                double fd = (evaluate(minus, model).energy - evaluate(plus, model).energy) / (2 * h);
                maxError = std::max(maxError, std::abs(fd - r.forces[j][k]));
            }
            require(net.norm() < 1.e-7, "translation symmetry");
            maxTorque = std::max(maxTorque, torque.norm());
            auto b = a;
            for (auto &x : b)
                x.r = V(x.r[2], x.r[0], x.r[1]) + V(.31, -1.22, .44);
            auto t = evaluate(b, model);
            require(std::abs(t.energy - r.energy) < 1.e-6, "rotation invariance");
            V v(.33, .5, -.17);
            double rho = 0;
            for (int i = 0; i < int(r.occ.size()); ++i) {
                double psi = pointValue(a, r, model, i, v);
                rho += r.occ[i] * psi * psi;
            }
            require(std::abs(rho - pointValue(a, r, model, -1, v)) < 1.e-8,
                    "density matrix vs occupied orbitals");
        }
    }
    std::printf("force residual %.6g eV/A, torque %.6g eV\n", maxError, maxTorque);
    require(maxError < .002 && maxTorque < 1.e-6, "gradient check");
    mustFail([] { evaluate(Atoms{{1}, {3, {.02, 0, 0}}}); });
    mustFail([] { evaluate(Atoms{{11}}); });
    mustFail([] { evaluate(Atoms{{1, {NAN, 0, 0}}}); });
    mustFail([] { evaluate(Atoms(capacity + 1)); });
}
void vibrations(Workshop &w) {
    for (auto [id, expected] :
         std::array<std::pair<int, int>, 6>{{{1, 3}, {3, 9}, {4, 4}, {6, 1}, {0, 21}, {9, 30}}}) {
        w.load(id);
        minimum(w);
        w.vibrate();
        while (w.busy())
            w.advance();
        auto &h = w.harmonic;
        require(w.spectrumReady() && int(h.modes.size()) == expected, "vibration count");
        for (auto &m : h.modes) {
            V translation, rotation;
            double norm = 0;
            for (int i = 0; i < w.count(); ++i) {
                auto d = m.displacement[i] * w.atoms[i].mass();
                translation = translation + d;
                rotation = rotation + w.atoms[i].r.cross(d);
                norm += d.dot(m.displacement[i]);
            }
            require(m.frequency > 0 && std::abs(norm - 1) < 1.e-9, "negative frequency or mass norm");
            require(translation.norm() < 1e-8 && rotation.norm() < 1e-8, "rigid contribution");
        }
        if (id == 4)
            require(std::abs(h.modes[0].frequency - h.modes[1].frequency) < .1, "CO2 bending degeneracy");
        if (id == 6 || id == 1) {
            auto before = h.modes;
            auto initial = w.surface.energy;
            w.changeIsotope(true);
            require(initial == w.surface.energy, "isotope changed potential");
            require(w.spectrumReady() && w.lightModes.size() == before.size(), "unchanged Hessian");
            for (int j = 0; j < expected; j++) {
                double ratio = h.modes[j].frequency / before[j].frequency;
                if (id == 6)
                    require(std::abs(ratio - std::sqrt(elements[0].mass / elements[1].mass)) < 1e-9,
                            "D2 mass ratio");
                else {
                    require(waterMode(w.atoms, h.modes[j]) == j, "water assignment");
                    require(ratio > .68 && ratio < .78, "isotopic shift");
                }
            }
            w.changeIsotope(true);
            Harmonics refined;
            refined.begin(w.atoms, w.model, .001);
            while (refined.nextColumn()) {
            }
            for (int j = 0; j < expected; ++j)
                require(std::abs(refined.modes[j].frequency - h.modes[j].frequency) < .7,
                        "finite difference convergence");
        }
        if (id == 1) {
            w.choose(1);
            w.excite();
            require(w.motion == Workshop::Running && std::abs(kinetic(w.atoms) - .05) < 1e-11,
                    "mode excitation");
            require(momentum(w.atoms).norm() < 1e-8, "excitation moved COM");
            w.stop();
        }
    }
}
void assembly(Workshop &w) {
    w.load(int(presets().size()) - 1);
    w.element = 4;
    w.insert({});
    w.element = 0;
    w.insert({-1.53, -1.15, .08});
    w.insert({1.65, -.98, -.08});
    require(w.count() == 3 && !Workshop::displayBond(w.atoms, w.surface, 0, 1), "assembly setup");
    auto drop = minimum(w);
    for (int i : {1, 2}) {
        require(Workshop::displayBond(w.atoms, w.surface, 0, i), "no OH bond");
        require(std::abs((w.atoms[0].r - w.atoms[i].r).norm() - .95921) < .001, "OH length");
    }
    require(drop < -6, "geometry energy");
    w.undo(false);
    require(w.surface.maxForce(w.atoms) > .4, "undo optimization");
    w.undo(true);
    require(w.surface.maxForce(w.atoms) < .001, "redo optimization");
    w.load(2);
    w.select(0);
    w.pin();
    auto fixed = w.atoms[0].r;
    minimum(w);
    w.warm(300);
    for (int i = 0; i < 20; ++i)
        w.advance();
    require(w.atoms[0].r == fixed && w.atoms[0].v == V(), "fixed atom moved");
    w.switchModel(1);
    require(w.model == 1 && w.log.size() == 1, "switch GFN");
    w.switchModel(2);
}
void saddle(Workshop &w) {
    for (double sign : {1., -1.}) {
        w.load(11);
        w.tab = 2;
        w.vibrate();
        while (w.busy())
            w.advance();
        auto start = w.surface.energy;
        require(w.spectrumReady() && w.harmonic.modes.front().frequency < -800, "planar ammonia saddle");
        w.escapeSaddle(sign);
        while (w.busy())
            w.advance();
        require(w.spectrumReady() && w.harmonic.modes.front().frequency > 900, "ammonia pyramidal minimum");
        require(w.surface.energy < start - .25, "saddle escape energy");
        std::printf("NH3 saddle displacement %+.0f, dE %.7f eV, lowest %.3f cm^-1\n", sign,
                    w.surface.energy - start, w.harmonic.modes[0].frequency);
    }
    w.tab = 0;
}
void dynamics(Workshop &w) {
    auto boost = w.atoms;
    thermalize(boost, 300, 41);
    for (auto &x : boost)
        x.v = x.v + V(.04, -.05, .07);
    require(std::abs(temperatureOf(boost) - 300) < 1e-8, "translation counted as heat");
    double lastError = 0;
    for (double dt : {.2, .1, .05}) {
        w.load(2);
        minimum(w);
        w.stepSize = dt;
        w.warm(300);
        require(std::abs(w.temperature() - 300) < 1.e-9, "thermalization");
        double u = w.log[0].total(), maxError = 0;
        for (int i = 0; i < 100 / dt; ++i) {
            w.advance();
            maxError = std::max(maxError, std::abs(w.log.back().total() - u));
        }
        std::printf("dt %.2f fs, 100 fs, max |dE| %.9g eV\n", dt, maxError);
        require(std::abs(w.log.back().time - 100) < 1e-7, "simulation stalled");
        require(maxError < .0001 && momentum(w.atoms).norm() < 1.e-7, "NVE conservation");
        if (lastError)
            require(maxError < .3 * lastError && maxError > .2 * lastError, "second order convergence");
        lastError = maxError;
    }
}
void files(Workshop &w) {
    QTemporaryDir dir;
    require(dir.isValid(), "temporary directory");
    auto file = dir.filePath("saved.axiom"), xyz = dir.filePath("input.xyz"),
         csv = dir.filePath("data.csv");
    w.demoBranch();
    w.saveStudy(file);
    w.exportCSV(csv);
    auto end = w.log.back().atoms;
    auto initial = w.atoms;
    w.exportXYZ(xyz, false);
    w.load(3);
    w.importXYZ(xyz);
    for (int j = 0; j < 3; ++j)
        require(w.atoms[j].r == initial[j].r, "XYZ coordinates");
    w.openStudy(file);
    require(w.atoms == initial && w.current == 454 && w.log.size() == 601 && w.alternative.size() == 601,
            "study round trip");
    for (int i = 0; i < 146; ++i)
        w.advance();
    require(w.atoms == end, "restart divergence");
    w.openStudy(file);
    w.swapBranch();
    require(w.friction == 0, "branch not restored");
    w.swapBranch();
    w.seek(0);
    w.replay();
    while (w.busy())
        w.advance();
    require(w.atoms == end && w.current == 600, "replay divergence");
    QFile source(file);
    require(source.open(QIODevice::ReadOnly), "saved file missing");
    auto obj = QJsonDocument::fromJson(source.readAll()).object();
    source.close();
    auto invalid = [&](QJsonObject bad) {
        QFile f(file);
        require(f.open(QIODevice::WriteOnly), "test write");
        f.write(QJsonDocument(bad).toJson(QJsonDocument::Compact));
        f.close();
        mustFail([&] { w.openStudy(file); });
        require(w.atoms == end && w.current == 600, "non-transactional import");
    };
    auto bad = obj;
    bad["version"] = 77;
    invalid(bad);
    bad = obj;
    bad["cursor"] = -2;
    invalid(bad);
    bad = obj;
    bad["frames"] = QJsonArray{QJsonArray{1.}};
    invalid(bad);
    bad = obj;
    bad["atoms"] = QJsonArray{QJsonArray{"Xe", false}};
    invalid(bad);
    w.load(1);
    w.vibrate();
    while (w.busy())
        w.advance();
    w.changeIsotope(true);
    w.tab = 2;
    w.choose(2);
    w.saveStudy(file);
    w.exportCSV(csv, true);
    w.load(0);
    w.openStudy(file);
    while (w.busy())
        w.advance();
    require(w.chosen == 2 && w.spectrumReady() && waterKind(w.atoms) == 1, "spectrum replay");
}
} // namespace
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        Workshop w;
        std::printf("Workshop / %s\n", qPrintable(w.integrator.backend));
        singlePoints();
        assembly(w);
        vibrations(w);
        saddle(w);
        dynamics(w);
        files(w);
        puts("Geometry, dynamics, harmonic modes, constraints, XYZ and restart OK");
        return 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "Workshop test failed: %s\n", e.what());
        return 1;
    }
}
