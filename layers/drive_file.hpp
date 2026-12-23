#pragma once
#include "record.hpp"
#include "axiom96.h"
#include <type_traits>
namespace layers {
struct DriveHeader {
    char magic[8] = {'A', 'X', 'M', 'D', '0', '0', '0', '1'};
    u64 seed = 42;
    u32 source = 0, frames = 0;
    int32_t layer = 0, angle = 0, strength = 0, left = 0;
};
static_assert(std::is_trivially_copyable_v<ax96_frame> && sizeof(DriveHeader) == 40 &&
              sizeof(ax96_frame) == 4736);
inline u32 crc(const char *data, size_t size) {
    return u32(crc32(0, reinterpret_cast<const Bytef *>(data), uInt(size)));
}
inline u32 identity(const fs::path &root) {
    auto cells = readSmall(root / "quench.axp");
    require(cells.size() > 4, "Missing quench data");
    cells.resize(cells.size() - 4);
    cells += readSmall(root / "parents.csv");
    return crc(cells.data(), cells.size());
}
inline bool validPulse(int layer, int angle, int k) {
    return layer >= 1 && layer <= 6 && angle >= -90 && angle <= 210 && (angle - 30) % 60 == 0 && k >= 1 &&
           k <= 3;
}
inline Vec vectorOf(ax96_vector v) {
    return {v.x, v.y, v.z};
}
inline ax96_vector recordOf(Vec v) {
    return {v.x, v.y, v.z};
}
inline Sites endpoints(const ax96_frame &f) {
    Sites r{};
    for (int i = 0; i < count; i++)
        r[i] = vectorOf(f.position[i]);
    return r;
}
struct Track {
    DriveHeader h;
    std::vector<ax96_frame> pages;
    void save(const fs::path &path) const {
        DriveHeader header = h;
        header.frames = u32(pages.size());
        std::string data(reinterpret_cast<const char *>(&header), sizeof(header));
        data.append(reinterpret_cast<const char *>(pages.data()), pages.size() * sizeof(ax96_frame));
        u32 code = crc(data.data(), data.size());
        data.append(reinterpret_cast<const char *>(&code), 4);
        atomic(path, data);
    }
    static Track load(const fs::path &path, u32 source) {
        constexpr size_t limit = AX96_MAX_PULSES * AX96_TICKS + 1;
        auto raw = readSmall(path, sizeof(DriveHeader) + limit * sizeof(ax96_frame) + 4);
        require(raw.size() >= sizeof(DriveHeader) + 4, "Truncated AXD");
        Track t;
        auto &h = t.h;
        u32 stamp;
        std::memcpy(&stamp, raw.data() + raw.size() - 4, 4);
        require(stamp == crc(raw.data(), raw.size() - 4), "AXD checksum mismatch");
        std::memcpy(&h, raw.data(), sizeof(h));
        require(raw.substr(0, 8) == "AXMD0001" && h.seed && h.frames > 0 && h.frames <= limit &&
                    source == h.source && raw.size() == sizeof(h) + 4 + h.frames * sizeof(ax96_frame),
                "Incompatible drive file or source");
        int progress = int(h.frames - 1) % AX96_TICKS;
        require(h.left >= 0 && h.left <= AX96_TICKS &&
                    (progress ? (h.left == AX96_TICKS - progress)
                              : h.left == 0 || (h.left == AX96_TICKS && h.frames < limit)) &&
                    ((h.left || h.frames > 1) ? validPulse(h.layer, h.angle, h.strength)
                                              : !(h.layer || h.angle || h.strength)),
                "Invalid drive progress");
        t.pages.resize(h.frames);
        std::memcpy(t.pages.data(), raw.data() + sizeof(h), h.frames * sizeof(ax96_frame));
        for (unsigned i = 0; i < h.frames; ++i) {
            const auto &f = t.pages[i];
            unsigned elapsed = i ? 10 * ((i - 1) % AX96_TICKS + 1) : 0;
            require(f.refinement <= 2 && f.time_fs == 10 * i && f.elapsed_fs == elapsed &&
                        (i ? validPulse(f.layer, f.angle_deg, f.strength)
                           : !(f.layer || f.angle_deg || f.strength)) &&
                        f.sequence[6] == 0 && f.sequence[7] == 0 &&
                        std::all_of(f.sequence, f.sequence + 6,
                                    [](char c) { return c == 'A' || c == 'B' || c == 'C' || c == '-'; }) &&
                        f.hcp <= 96 && f.fcc <= 96 - f.hcp && between(f.temperature_K, 0., 1.e4) &&
                        between(f.kinetic_eV, 0., 1000.) && between(f.potential_eV, -1.e4, 1.e4) &&
                        between(f.trap_eV, 0., 1.e4) && between(f.work_eV, -1.e4, 1.e4) &&
                        between(f.heat_eV, -1.e4, 1.e4) && between(f.drift_eV, -.01, .01) &&
                        between(f.dx_A, -64., 64.) && between(f.dy_A, -64., 64.) &&
                        between(f.goal_x_A, -10., 10.) && between(f.goal_y_A, -10., 10.),
                    "Invalid drive measurements");
            if (elapsed > 10) {
                const auto &prev = t.pages[i - 1];
                require(prev.layer == f.layer && prev.angle_deg == f.angle_deg &&
                            prev.strength == f.strength,
                        "Pulse changed mid-flight");
            }
            if (i + 1 == h.frames && h.left != AX96_TICKS) {
                require(int(f.layer) == h.layer && f.angle_deg == h.angle && int(f.strength) == h.strength,
                        "Invalid pulse parameters");
            }
            for (int j = 0; j < count; j++) {
                Vec p = vectorOf(f.position[j]), v = vectorOf(f.velocity[j]);
                require(finite(p) && extent(p) < 100. && finite(v) && extent(v) < 1.,
                        "Invalid drive state");
            }
        }
        return t;
    }
};
inline Sites projection(const fs::path &root) {
    auto data = Track::load(root / "drive.axd", identity(root));
    require(!data.h.left && data.pages.size() > 1, "Finish the drive before cooling");
    return endpoints(data.pages.back());
}
} // namespace layers
