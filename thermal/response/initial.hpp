#pragma once
#include "cayley.hpp"
#include "../isobar/chamber.hpp"

namespace response {
struct Source {
    Vec L;
    double temperature;
    Paths r;
    u32 crc;

    static Source read(const fs::path &path) {
        Checkpoint s;
        s.data = readSmall(path, isobar::maxBytes);
        if (s.data.starts_with("AXNP0001")) {
            auto result = isobar::Run::decode(s);
            require(result.finished(), "Complete the isobaric run before starting motion");
            auto &q = result.chain;
            return {q.box.L, q.T, std::move(q.positions), s.checksum(s.data.size() - 4)};
        }
        if (s.data.starts_with("AXPH0001")) {
            int stage;
            auto sample = s.restore(path, stage);
            require((stage == P4 || stage == Hot) && sample.sweeps == u64(totals[stage]),
                    "Expected final 4K or hot sample");
            return {sample.box.L, sample.T, std::move(sample.positions), s.checksum(s.data.size() - 4)};
        }
        require(s.data.size() >= 68 && s.data.starts_with("AXTP0001"),
                "Expected last.axt, isobar.axn or AXP");
        const auto checksum = s.checksum(s.data.size() - 4);
        require(s.get<u32>() == count, "Wrong molecule count");
        auto p = s.get<u32>();
        require(p >= 16 && p <= 256 && std::has_single_bit(p) && s.data.size() == 68 + p * sizeof(Sites),
                "Wrong path size");
        Vec L = s.get<Vec>();
        double t = s.get<double>();
        auto seed = s.get<u64>();
        auto warm = s.get<u32>(), measures = s.get<u32>();
        auto n = count / volume(L);
        require(between(n, .020 - 1.e-12, .028 + 1.e-12) && norm(L - dimensions(n)) < 1.e-8 &&
                    between(t, 4., 30.) && seed && seed < (1ULL << 53) && warm % 10 == 0 &&
                    measures % 10 == 0 && warm <= 100000 && measures >= 10 && measures <= 100000,
                "Invalid thermal condition");
        Paths paths(p);
        for (auto &plane : paths)
            plane = s.get<Sites>();
        require(s.get<u32>() == checksum, "Corrupt thermal paths");
        return {L, t, std::move(paths), checksum};
    }
};
} // namespace response
