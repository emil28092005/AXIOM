#pragma once
#include "precision.h"
#include <memory>
#include <QProcess>
#include <QCoreApplication>
#include <QFileInfo>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>

class Hydrogen {
  public:
    using Point = std::array<double, 16>;
    std::array<Point, 501> grid;
    std::array<std::array<double, 4>, 801> radial;
    static constexpr double a0 = .529177210903;
    static constexpr double step = .01;
    static constexpr double reducedMass = 52.19842464489176; // mp/2 in eV fs²/Å²
    static constexpr double minR = .25, maxR = 5.25;
    static constexpr double timestep = .002;
    double minimum = 0, r = 3.2, velocity = 0, time = 0, released = 0, launchEnergy = 0;
    bool triplet = false, bath = true, moving = false, ended = false;
    bool launched = false;
    QString backend;
    std::shared_ptr<Precision> accurate;
    bool high = false;
    double incident = .08, friction = .16;
    double value(int i, int col) const {
        if (high && (col == 4 || col == 5))
            return accurate->values[i][col - 4];
        return grid[i][col];
    }
    void setHigh(bool enabled) {
        if (enabled && !accurate)
            accurate = std::make_shared<Precision>();
        high = enabled;
        locateMinimum();
        place(r);
    }
    Hydrogen() {
        QString base = QCoreApplication::applicationDirPath() + "/hydrogen";
        bool native = QFileInfo(base + "-rt").isExecutable() && !qEnvironmentVariableIsSet("AXIOM_RUST");
        backend = native ? "Rattle" : "Rust";
        QProcess solver;
        solver.start(native ? base + "-rt" : base, QStringList{});
        if (!solver.waitForStarted() || !solver.waitForFinished(120000) || solver.exitCode() != 0 ||
            solver.exitStatus() != QProcess::NormalExit)
            throw std::runtime_error("Hydrogen kernel failed: " + solver.errorString().toStdString());
        QByteArray bytes = solver.readAllStandardOutput();
        if (size_t(bytes.size()) != sizeof(grid) + sizeof(radial))
            throw std::runtime_error("Wrong size of hydrogen table");
        memcpy(grid.data(), bytes.constData(), sizeof(grid));
        memcpy(radial.data(), bytes.constData() + sizeof(grid), sizeof(radial));
        for (int i = 0; i <= 500; i++) {
            for (double x : grid[i])
                if (!std::isfinite(x))
                    throw std::runtime_error("Non-finite hydrogen data");
            if (std::abs(grid[i][0] - (minR + step * i)) > 1e-10)
                throw std::runtime_error("Wrong hydrogen axis");
        }
        locateMinimum();
    }
    void locateMinimum() {
        double lo = .45, hi = 1.25;
        for (int i = 0; i < 60; i++) {
            double mid = (lo + hi) / 2;
            if (slope(mid, 4) > 0)
                hi = mid;
            else
                lo = mid;
        }
        minimum = (lo + hi) / 2;
    }
    // Cubic Hermite interpolation. The same polynomial supplies energy and its derivative.
    double tangent(int i, int col) const {
        // Five-point one-sided slopes keep boundary cells at the same order.
        if (i < 2 || i > 498) {
            int s = i < 2 ? 1 : -1;
            auto y = [&](int k) { return value(s > 0 ? k : 500 - k, col); };
            if (i == 0 || i == 500)
                return s * (-25 * y(0) + 48 * y(1) - 36 * y(2) + 16 * y(3) - 3 * y(4)) / 12.;
            return s * (-3 * y(0) - 10 * y(1) + 18 * y(2) - 6 * y(3) + y(4)) / 12.;
        }
        return (value(i - 2, col) - 8 * value(i - 1, col) + 8 * value(i + 1, col) - value(i + 2, col)) /
               12.;
    }
    double interp(double x, int col, bool derivative = false) const {
        double u = std::clamp((x - minR) / step, 0., 500.);
        int i = std::min(499, int(u));
        double t = u - i, y = value(i, col), dy = value(i + 1, col) - y;
        double l = tangent(i, col), h = tangent(i + 1, col);
        double b = 3 * dy - 2 * l - h, a = l + h - 2 * dy;
        return derivative ? ((3 * a * t + 2 * b) * t + l) / step : ((a * t + b) * t + l) * t + y;
    }
    double slope(double x, int col) const { return interp(x, col, true); }
    double potential() const { return interp(r, triplet ? 5 : 4); }
    double force() const { return -slope(r, triplet ? 5 : 4); }
    double kinetic() const { return .5 * reducedMass * velocity * velocity; }
    double total() const { return kinetic() + potential(); }
    double weight() const { return triplet ? .5 : interp(r, 7); }
    double gCoeff() const { return (1 - weight()) / (1 + interp(r, 6)); }
    double uCoeff() const { return weight() / (1 - interp(r, 6)); }
    double ao(double x) const {
        return grid[0][8] * exp(-3.42525091 * x * x) + grid[0][9] * exp(-.62391373 * x * x) +
               grid[0][10] * exp(-.1688554 * x * x);
    }
    double density(double x, double y, double z, bool difference) const {
        double half = r / (2 * a0);
        if (high)
            return accurate->density(r, triplet, half, x, y, z, difference) / (a0 * a0 * a0);
        double a = ao(sqrt((x - half) * (x - half) + y * y + z * z));
        double b = ao(sqrt((x + half) * (x + half) + y * y + z * z));
        double rho = gCoeff() * (a + b) * (a + b) + uCoeff() * (a - b) * (a - b);
        return (rho - (difference ? a * a + b * b : 0)) / (a0 * a0 * a0);
    }
    void place(double x) {
        r = std::clamp(x, minR, maxR);
        time = velocity = released = 0;
        moving = ended = launched = false;
        launchEnergy = total();
    }
    void collide() {
        place(3.2);
        velocity = -incident;
        launchEnergy = total();
        launched = moving = true;
    }
    void toggle() {
        if (ended || !launched)
            collide();
        else
            moving = !moving;
    }
    // The optional friction is an external energy sink, localized near the well.
    void drain() {
        if (!bath)
            return;
        double before = kinetic(), u = (r - .82) / .64;
        velocity *= exp(-.5 * timestep * friction * exp(-u * u));
        released += before - kinetic();
    }
    void advance(int n) {
        for (int i = 0; i < n && !ended; ++i) {
            drain();
            velocity += .5 * timestep * force() / reducedMass;
            r += velocity * timestep;
            if (r < minR || r >= maxR) {
                r = std::clamp(r, minR, maxR);
                ended = true;
                moving = false;
            }
            velocity += .5 * timestep * force() / reducedMass;
            drain();
            time += timestep;
            if (!triplet && bath && time > 50 && total() - interp(minimum, 4) < 1e-5)
                ended = true;
            if (time >= 300)
                ended = true;
            if (ended)
                moving = false;
        }
    }
    double probability(int orbital, double x) const {
        double v = std::clamp(x / .05, 0., 800.);
        int i = std::min(799, int(v));
        return std::lerp(radial[i][orbital - 1], radial[i + 1][orbital - 1], v - i);
    }
    static double coherent(double x, double y, double z, double cosine, bool delta) {
        double radius = std::sqrt(x * x + y * y + z * z);
        double a = std::exp(-radius) / std::sqrt(3.141592653589793);
        double b = x * std::exp(-.5 * radius) / std::sqrt(32 * 3.141592653589793);
        double change = a * b * cosine;
        return (delta ? change : .5 * (a * a + b * b) + change) / (a0 * a0 * a0);
    }
    static double atomDensity(int orbital, double x, double y, double z) {
        double r = sqrt(x * x + y * y + z * z), pi = 3.141592653589793, density;
        if (orbital == 1)
            density = exp(-2 * r) / pi;
        else if (orbital == 2)
            density = (2 - r) * (2 - r) * exp(-r) / (32 * pi);
        else if (orbital == 3)
            density = x * x * exp(-r) / (32 * pi);
        else
            density = 2 * x * x * y * y * exp(-2 * r / 3) / (81 * 81 * pi);
        return density / (a0 * a0 * a0);
    }
};
