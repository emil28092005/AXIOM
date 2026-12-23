#pragma once
#include "hydrogen.h"
#include <QFile>
#include <memory>

// Vibrations on one of four electronic ground-state potentials. In each case
// solve a new nuclear problem for each reduced mass. The grid is in Å.
struct Spectrum {
    static constexpr double dx = .01, hPlanck = 4.135667696923859, toCM = 8065.54393734921;
    static constexpr double experiment[3] = {4161.16636, 3632.16052, 2993.61706};
    static constexpr int n = 501, count = 6;
    using Wave = std::array<double, n>;
    struct Level {
        double energy;
        Wave u;
    };
    using Series = std::array<Level, count>;
    struct Curve {
        Wave potential;
        std::array<Series, 3> eigen;
        double re, depth;
        void minimum() {
            auto it = std::min_element(potential.begin(), potential.end());
            int i = int(it - potential.begin());
            if (i < 2 || i >= n - 2)
                throw std::runtime_error("Potential has no minimum");
            // Quartic through the 5 points bracketing the well bottom.
            double a = (it[-2] - 4 * it[-1] + 6 * it[0] - 4 * it[1] + it[2]) / 24;
            double b = (-it[-2] + 2 * it[-1] - 2 * it[1] + it[2]) / 12;
            double c = (it[1] + it[-1] - 2 * it[0]) / 2 - a;
            double d = (it[1] - it[-1]) / 2 - b;
            double x = 0;
            for (int j = 0; j < 5; j++)
                x -= (((4 * a * x + 3 * b) * x + 2 * c) * x + d) / ((12 * a * x + 6 * b) * x + 2 * c);
            re = .25 + (i + x) * dx;
            depth = -(it[0] + (((a * x + b) * x + c) * x + d) * x);
        }
        double delta(int isotope) const { return eigen[isotope][1].energy - eigen[isotope][0].energy; }
        double waveNumber(int isotope) const { return delta(isotope) * toCM; }
        double period(int isotope) const { return hPlanck / delta(isotope); }
    };
    std::array<Curve, 4> curves;
    QString backend;
    explicit Spectrum(const Hydrogen &h) {
        for (int i = 0; i < n; i++)
            curves[0].potential[i] = h.grid[i][4];
        QFile csv(":/quantum/curves.csv");
        if (!csv.open(QIODevice::ReadOnly))
            throw std::runtime_error("Missing energy surfaces");
        csv.readLine();
        for (int i = 0; i < n; i++) {
            auto words = csv.readLine().trimmed().split(',');
            if (words.size() != 4 || std::abs(words[0].toDouble() - (.25 + i * dx)) > 1.e-8)
                throw std::runtime_error("Invalid grid for nuclear problem");
            for (int b = 1; b < 4; b++) {
                bool valid = false;
                double x = words[b].toDouble(&valid);
                if (!valid || !std::isfinite(x) || x < -7 || x > 30)
                    throw std::runtime_error("Invalid energy");
                curves[b].potential[i] = x;
            }
        }
        QString base = QCoreApplication::applicationDirPath() + "/vibration";
        bool native = QFileInfo(base + "-rt").isExecutable() && !qEnvironmentVariableIsSet("AXIOM_RUST");
        backend = native ? "Rattle" : "Rust";
        for (auto &c : curves) {
            c.minimum();
            QProcess solver;
            solver.start(native ? base + "-rt" : base, QStringList{});
            if (!solver.waitForStarted())
                throw std::runtime_error("Nuclear solver not found");
            auto size = qint64(sizeof c.potential);
            if (solver.write(reinterpret_cast<const char *>(c.potential.data()), size) != size)
                throw std::runtime_error("Cannot send potential to nuclear solver");
            solver.closeWriteChannel();
            if (!solver.waitForFinished(60000) || solver.exitCode() != 0 ||
                solver.exitStatus() != QProcess::NormalExit)
                throw std::runtime_error("Nuclear solver failed");
            auto data = solver.readAllStandardOutput();
            static_assert(sizeof c.eigen == 3 * count * (n + 1) * sizeof(double));
            if (size_t(data.size()) != sizeof c.eigen)
                throw std::runtime_error("Nuclear solver returned incomplete data");
            memcpy(c.eigen.data(), data.constData(), sizeof c.eigen);
            for (const auto &series : c.eigen) {
                double prev = -c.depth;
                for (auto &level : series) {
                    if (!(level.energy > prev && level.energy < 0))
                        throw std::runtime_error("Invalid vibrational level");
                    prev = level.energy;
                    double norm = 0;
                    for (double v : level.u)
                        norm += v * v * dx;
                    if (!std::isfinite(norm) || std::abs(norm - 1) > 1.e-6)
                        throw std::runtime_error("Invalid nuclear wavefunction");
                }
            }
        }
    }
    static Wave density(const Series &levels, int level, bool packet, double phase) {
        Wave rho;
        double mix = std::cos(phase * 6.283185307179586);
        for (int i = 0; i < n; i++) {
            double a = levels[0].u[i], b = levels[1].u[i], u = levels[level].u[i];
            rho[i] = packet ? .5 * (a * a + b * b) + a * b * mix : u * u;
        }
        return rho;
    }
};
