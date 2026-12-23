#pragma once
#include <QFile>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <vector>

// Tabulated cc-pVQZ FCI. Store log(rho/(rho_A+rho_B)) in prolate coordinates.
// SVD only compresses the density. Energies and forces use the full R grid.
class Precision {
    static constexpr int np = 129, nq = 97, plane = np * nq, atomic = 4096;
    int rank;
    std::vector<float> data;
    mutable std::vector<float> slice;
    mutable bool savedTriplet = false;
    mutable double savedR = -1;
    // Four-point cubic Lagrange interpolation, mirrored in the Vulkan shader.
    template <class F> static double sample(double x, int n, F get) {
        x = std::clamp(x, 0., double(n - 1));
        int i = std::clamp(int(x) - 1, 0, n - 4);
        double t = x - i;
        return (-get(i) * (t - 1) * (t - 2) * (t - 3) + 3 * get(i + 1) * t * (t - 2) * (t - 3) -
                3 * get(i + 2) * t * (t - 1) * (t - 3) + get(i + 3) * t * (t - 1) * (t - 2)) /
               6.;
    }
    double single(double r) const {
        return std::exp(sample(r * 200, atomic, [&](int i) { return double(data[i]); }));
    }

  public:
    std::array<std::array<double, 4>, 501> values;
    Precision() {
        QFile csv(":/quantum/ccq.csv"), bin(":/quantum/ccq.bin");
        if (!csv.open(QIODevice::ReadOnly) || !bin.open(QIODevice::ReadOnly))
            throw std::runtime_error("Missing cc-pVQZ data");
        csv.readLine();
        for (int i = 0; i <= 500; i++) {
            auto columns = csv.readLine().trimmed().split(',');
            if (columns.size() != 5 || std::abs(columns[0].toDouble() - (.25 + .01 * i)) > 1.e-9)
                throw std::runtime_error("Invalid cc-pVQZ grid");
            for (int j = 0; j < 4; j++) {
                bool ok = false;
                values[i][j] = columns[1 + j].toDouble(&ok);
                if (!ok || !std::isfinite(values[i][j]))
                    throw std::runtime_error("Invalid cc-pVQZ row");
            }
        }
        std::array<quint32, 4> hdr;
        if (bin.read(reinterpret_cast<char *>(hdr.data()), 16) != 16 || hdr[0] != 501 || hdr[1] != np ||
            hdr[2] != nq || hdr[3] == 0 || hdr[3] > 256)
            throw std::runtime_error("Invalid cc-pVQZ density header");
        rank = hdr[3];
        data.resize(atomic + rank * (1002 + plane));
        auto bytes = qint64(sizeof(float) * data.size());
        if (bin.read(reinterpret_cast<char *>(data.data()), bytes) != bytes || !bin.atEnd())
            throw std::runtime_error("Invalid cc-pVQZ density table");
        slice.resize(atomic + plane);
        std::copy_n(data.data(), atomic, slice.data());
    }

    // Interpolate the coefficients along R before forming a single 2D field.
    const std::vector<float> &field(double r, bool triplet) const {
        if (r == savedR && triplet == savedTriplet)
            return slice;
        double x = std::clamp((r - .25) * 100., 0., 500.);
        auto out = slice.data() + atomic;
        std::fill_n(out, plane, 0.f);
        for (int k = 0; k < rank; k++) {
            auto at = [&](int j) -> double { return data[atomic + rank * (2 * j + int(triplet)) + k]; };
            float w = sample(x, 501, at);
            auto v = data.data() + atomic + 1002 * rank + k * plane;
            for (int j = 0; j < plane; ++j)
                out[j] += w * v[j];
        }
        savedTriplet = triplet;
        savedR = r;
        return slice;
    }
    double density(double r, bool triplet, double d, double x, double y, double z, bool difference) const {
        double a = std::sqrt((x - d) * (x - d) + y * y + z * z),
               b = std::sqrt((x + d) * (x + d) + y * y + z * z);
        double p = std::max((a + b) * .5 - d, 0.);
        double q = std::min(std::abs(a - b) / (2 * d), 1.);
        double u = std::min(128., 128. * std::sqrt(p / 10.)), v = 96. * (1 - std::sqrt(1. - q));
        auto point = field(r, triplet).data() + atomic;
        double ratio = sample(
            v, nq, [&](int j) { return sample(u, np, [&](int i) { return double(point[i + j * np]); }); });
        return (single(a) + single(b)) * (difference ? std::expm1(ratio) : std::exp(ratio));
    }
};
