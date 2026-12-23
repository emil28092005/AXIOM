#pragma once
#include "render.h"
#include <QProcess>
#include <QCoreApplication>
#include <QQuaternion>
#include <QDir>
#include <random>
#include <cmath>
#include <array>
#include <stdexcept>
#include <algorithm>
class Engine {
    QProcess kernel;

  public:
    std::array<double, 16 + 192 * 6> data{};
    double elapsed = 0;
    int size = 24;
    double radius = 4.5, target = 285, wall = 6;
    bool thermo = true, exact = false;
    QString backend;
    Engine() {
        auto path = QCoreApplication::applicationDirPath();
        bool native = QFile::exists(path + "/kernel-rt") && !qEnvironmentVariableIsSet("AXIOM_RUST");
        backend = native ? "Rattle" : "Rust";
        kernel.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        kernel.start(path + (native ? "/kernel-rt" : "/kernel"), QStringList{});
        if (!kernel.waitForStarted(5000))
            throw std::runtime_error(kernel.errorString().toStdString());
    }
    ~Engine() {
        kernel.closeWriteChannel();
        if (!kernel.waitForFinished(1000)) {
            kernel.kill();
            kernel.waitForFinished();
        }
    }
    QVector3D atom(int i) const {
        auto p = data.data() + 16 + i * 6;
        return QVector3D(p[0], p[1], p[2]);
    }
    double total() const { return (data[6] + data[7]) / size; }
    void advance(int n) {
        data[0] = size;
        data[1] = n;
        data[2] = exact ? 0 : radius;
        data[3] = wall;
        data[4] = thermo ? target : 0;
        qint64 len = sizeof(data);
        if (kernel.write((const char *)data.data(), len) != len)
            throw std::runtime_error("Kernel write failed");
        auto dst = (char *)data.data();
        while (len > 0) {
            if (!kernel.bytesAvailable() && !kernel.waitForReadyRead(30000))
                throw std::runtime_error("Kernel timeout or failure");
            auto got = kernel.read(dst, len);
            if (got <= 0)
                throw std::runtime_error("Unexpected EOF");
            dst += got;
            len -= got;
        }
        for (double x : data)
            if (!std::isfinite(x))
                throw std::runtime_error("Unstable integration");
        elapsed += 0.25 * n;
    }
    void reset(bool preheat = true) {
        data.fill(0);
        std::mt19937 rng(403);
        std::uniform_real_distribution<float> uniform(-1, 1);
        std::normal_distribution<double> norm(0, 1);
        std::vector<QVector3D> points;
        wall = size == 2 ? 5.0 : std::cbrt(7.2 * size) + .8;
        for (int i = -3; i <= 3; i++)
            for (int j = -3; j <= 3; j++)
                for (int k = -3; k <= 3; k++) {
                    if ((i + j + k) % 2 == 0)
                        points.push_back(QVector3D(i, j, k) * 2.43f +
                                         QVector3D(uniform(rng), uniform(rng), uniform(rng)) * .08f);
                }
        std::sort(points.begin(), points.end(),
                  [](auto a, auto b) { return a.lengthSquared() < b.lengthSquared(); });
        if (size == 2) {
            points[0] = {-1.55, 0, 0};
            points[1] = {1.55, 0, 0};
        }
        for (int i = 0; i < size; i++) {
            auto q = QQuaternion(uniform(rng), uniform(rng), uniform(rng), uniform(rng)).normalized();
            if (size == 2)
                q = QQuaternion::fromEulerAngles(0, 0, i ? -90 : 33.38);
            for (int a = 0; a < 3; a++) {
                auto v = points[i];
                if (a)
                    v += q.rotatedVector(QVector3D(a == 1 ? .845f : -.845f, .557f, 0));
                auto ptr = data.data() + 16 + (3 * i + a) * 6;
                for (int d = 0; d < 3; d++) {
                    ptr[d] = v[d];
                    ptr[d + 3] = norm(rng) * sqrt(.0001 * .00831446 * target / (a ? 1.008 : 15.9994));
                }
            }
        }
        bool keep = thermo;
        thermo = true;
        advance(!preheat || size == 2 ? 0 : 600);
        thermo = keep;
        elapsed = 0;
    }
    int tier(int a, int b) const {
        double dist = (atom(a * 3) - atom(b * 3)).length();
        return exact || dist <= radius ? 0 : dist >= radius + 1.5 ? 2 : 1;
    }
    std::vector<Ball> scene(QQuaternion q, int focus, bool lod, float scale = 1) const {
        std::vector<Ball> out;
        const QVector3D palette[] = {{.11, .93, .78}, {1, .69, .21}, {.31, .51, .98}, {1, .35, .24}};
        for (int i = 0; i < size; i++) {
            auto color = palette[i == focus ? 3 : tier(i, focus)];
            for (int a = 0; a < 3; a++) {
                auto pos = q.rotatedVector(atom(3 * i + a));
                auto rgb = a ? QVector3D(.81, .87, .95) : QVector3D(.99, .235, .15);
                if (lod)
                    rgb = a ? color * .54f + QVector3D(.42, .42, .43) : color;
                out.push_back({pos.x(), pos.y(), pos.z(), scale * (a ? .455f : .775f), rgb.x(), rgb.y(),
                               rgb.z(), float(i)});
            }
        }
        return out;
    }
};
