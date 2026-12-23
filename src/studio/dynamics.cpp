#include "dynamics.h"
#include <QCoreApplication>
#include <QFile>
#include <random>
#include <numeric>

namespace chem {
double kinetic(const Atoms &a) {
    double k = 0;
    for (auto &x : a)
        k += .5 * amu * x.mass() * x.v.dot(x.v);
    return k;
}
V momentum(const Atoms &a) {
    V p;
    for (auto &x : a)
        p = p + x.v * x.mass();
    return p * amu;
}
int degrees(const Atoms &a) {
    int mobile = 0;
    for (auto &x : a)
        if (!x.fixed)
            ++mobile;
    return std::max(0, 3 * mobile - (mobile == int(a.size()) ? 3 : 0));
}
double temperatureOf(const Atoms &a) {
    int dof = degrees(a);
    if (!dof)
        return 0;
    double mass = 0;
    bool free = true;
    for (auto &x : a) {
        mass += x.mass();
        free &= !x.fixed;
    }
    V com = free ? momentum(a) / (amu * mass) : V{};
    double k = 0;
    for (auto &x : a) {
        auto v = x.v - com;
        k += amu * x.mass() * v.dot(v);
    }
    return k / (dof * kb);
}
void thermalize(Atoms &a, double kelvin, unsigned seed) {
    int dof = degrees(a);
    if (dof <= 0 || !(kelvin >= 0 && kelvin <= 2000))
        throw std::runtime_error("Нужна хотя бы одна свободная степень движения");
    std::mt19937 rng(seed);
    std::normal_distribution<double> normal(0, 1);
    double mass = 0;
    bool free = true;
    for (auto &x : a) {
        x.v = {};
        if (x.fixed) {
            free = false;
            continue;
        }
        for (auto &v : x.v.data)
            v = normal(rng) / std::sqrt(x.mass());
        mass += x.mass();
    }
    if (free) {
        V mean = momentum(a) / (amu * mass);
        for (auto &x : a)
            x.v = x.v - mean;
    }
    double scale = std::sqrt(.5 * dof * kb * kelvin / kinetic(a));
    for (auto &x : a)
        x.v = x.v * scale;
}
Integrator::Integrator() {
    auto dir = QCoreApplication::applicationDirPath() + "/ensemble";
    bool native = QFile::exists(dir + "-rt") && !qEnvironmentVariableIsSet("AXIOM_RUST");
    backend = native ? "Rattle" : "Rust";
    kernel.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    kernel.start(native ? dir + "-rt" : dir, QStringList{});
    if (!kernel.waitForStarted(5000))
        throw std::runtime_error(kernel.errorString().toStdString());
}
Integrator::~Integrator() {
    kernel.closeWriteChannel();
    if (!kernel.waitForFinished(1000)) {
        kernel.kill();
        kernel.waitForFinished();
    }
}
double Integrator::half(Atoms &a, const Result &surface, int phase, double dt, double decay) {
    std::array<double, 8 + capacity * 11> data{};
    data[0] = phase;
    data[1] = dt;
    data[2] = decay;
    for (size_t i = 0; i < a.size(); ++i) {
        double *p = data.data() + 8 + 11 * i;
        p[0] = a[i].mass();
        p[1] = a[i].fixed;
        for (int j = 0; j < 3; ++j) {
            p[j + 2] = a[i].r[j];
            p[j + 5] = a[i].v[j];
            p[j + 8] = surface.forces.at(i)[j];
        }
    }
    char *p = reinterpret_cast<char *>(data.data());
    qint64 left = sizeof(data);
    if (kernel.write(p, left) != left)
        throw std::runtime_error("Ошибка записи в ядро динамики");
    while (left) {
        if (!kernel.bytesAvailable() && !kernel.waitForReadyRead(3000))
            throw std::runtime_error("Ядро динамики не ответило");
        auto n = kernel.read(p, left);
        if (n <= 0)
            throw std::runtime_error("Ядро динамики остановилось");
        p += n;
        left -= n;
    }
    for (auto x : data)
        if (!std::isfinite(x))
            throw std::runtime_error("Неустойчивый шаг");
    for (size_t i = 0; i < a.size(); ++i)
        for (int j = 0; j < 3; ++j) {
            a[i].r[j] = data[10 + i * 11 + j];
            a[i].v[j] = data[13 + i * 11 + j];
        }
    return data[3];
}
double Integrator::advance(Atoms &a, Result &surface, int model, double dt, double gamma) {
    validate(a);
    if (!(dt > 0 && dt <= .5 && gamma >= 0 && gamma <= .5))
        throw std::runtime_error("Недопустимый шаг или трение");
    auto next = a;
    double decay = std::exp(-.5 * gamma * dt);
    half(next, surface, 1, dt, decay);
    auto r = evaluate(next, model);
    double k = half(next, r, 2, dt, decay);
    validate(next);
    if (std::abs(k - kinetic(next)) > 1e-9 * (k + 1))
        throw std::runtime_error("Ошибка кинетической энергии");
    a = std::move(next);
    surface = std::move(r);
    return k;
}
void Minimizer::reset(size_t n) {
    h.assign(n * n, 0.);
    for (size_t i = 0; i < n; i++)
        h[i * n + i] = .025;
}
bool Minimizer::step(Atoms &a, Result &surface, int model) {
    // Inverse BFGS on the unconstrained Cartesian coordinates. A fixed nucleus
    // contributes to the surface but its displacement and projected force are zero.
    if (surface.maxForce(a) < tolerance)
        return false;
    int n = int(a.size()) * 3;
    if (h.size() != size_t(n * n))
        reset(n);
    std::vector<double> f(n), p(n), y(n), hy(n);
    auto dot = [](const auto &x, const auto &v) {
        return std::inner_product(x.begin(), x.end(), v.begin(), 0.);
    };
    auto multiply = [&](auto &v, const auto &b) {
        for (int i = 0; i < n; ++i)
            v[i] = std::inner_product(b.begin(), b.end(), h.begin() + i * n, 0.);
    };
    for (int i = 0; i < n; ++i)
        if (!a[i / 3].fixed)
            f[i] = surface.forces[i / 3][i % 3];
    multiply(p, f);
    if (dot(p, f) <= 0) {
        reset(n);
        multiply(p, f);
    }
    double limit = 0;
    for (int i = 0; i < n; i += 3)
        limit = std::max(limit, V(p[i], p[i + 1], p[i + 2]).norm());
    double t = std::min(1., .13 / std::max(1e-12, limit));
    for (int trial = 0; trial < 16; ++trial, t *= .5) {
        Atoms b = a;
        for (int i = 0; i < n; ++i)
            b[i / 3].r[i % 3] += p[i] * t;
        Result next;
        try {
            next = evaluate(b, model);
        } catch (const std::exception &) {
            continue;
        }
        if (next.energy > surface.energy - .0001 * t * dot(p, f))
            continue;
        for (int i = 0; i < n; ++i) {
            p[i] *= t;
            if (!a[i / 3].fixed)
                y[i] = f[i] - next.forces[i / 3][i % 3];
        }
        double sy = dot(p, y);
        if (sy > 1.e-12) {
            multiply(hy, y);
            double scale = (1. + dot(y, hy) / sy) / sy;
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j)
                    h[i * n + j] += scale * p[i] * p[j] - (hy[i] * p[j] + p[i] * hy[j]) / sy;
        } else
            reset(n);
        a = std::move(b);
        surface = std::move(next);
        return true;
    }
    throw std::runtime_error("Поиск остановлен. Не удалось уменьшить энергию");
}
} // namespace chem
