#pragma once
#include "workflow.hpp"
namespace layers {
struct Observation : Frame {
    int hcp = 0, fcc = 0;
    double gap = 0, peak = 0, axial = 0, planar = 0;
    Index normal{};
    std::string pattern;
};

inline std::vector<Observation> chunk(const fs::path &root, int stage, int block) {
    const auto name = key(stage, block);
    std::string records = readSmall(root / "frames" / (name + ".csv"));
    std::istringstream xyz(readSmall(root / "frames" / (name + ".xyz")));
    std::replace(records.begin(), records.end(), ',', ' ');
    std::istringstream metrics(records);
    std::string line, label, species;
    std::vector<Observation> rows;
    while (std::getline(metrics, line)) {
        require(rows.size() < 32, "Too many observations in one block");
        std::istringstream src(line);
        Observation v{};
        v.stage = stage;
        src >> label >> v.index >> v.P >> v.T >> v.field;
        vectorIn(src, v.L);
        double volumeIn = 0;
        src >> volumeIn >> v.U >> v.K >> v.radius >> v.heat >> v.work >> v.drift >> v.rate >> v.fcc >>
            v.hcp >> v.gap >> v.normal[0] >> v.normal[1] >> v.normal[2] >> v.peak >> v.axial >> v.planar >>
            v.pattern;
        require(
            src && label == names[stage] && v.index >= 0 && v.index <= totals[stage] &&
                v.P == slicesAt[stage] && between(v.T, 0., 2000.) &&
                (stage < Quench || v.T == bathAt[stage]) && between(v.field, 0., 96.) &&
                between(v.radius, 0., 40.) && v.fcc >= 0 && v.hcp >= 0 && v.fcc <= 96 &&
                v.hcp <= 96 - v.fcc && v.pattern.size() == 6 &&
                v.pattern.find_first_not_of("ABC-") == std::string::npos && between(v.peak, 0., 1.001) &&
                between(v.axial, 0., 1.001) && between(v.planar, 0., 1.001) &&
                std::abs(volumeIn - volume(v.L)) < 1.e-6 &&
                std::all_of(v.normal.begin(), v.normal.end(), [](int j) { return j >= -32 && j <= 32; }),
            "Corrupt frame metrics");
        Cell cell(v.L);
        int n = 0;
        xyz >> n;
        require(xyz && n == count, "Expected 96 molecules per frame");
        std::getline(xyz, line);
        std::getline(xyz, line);
        require(line.find(" step=" + std::to_string(v.index) + " stage=" + label + " ") !=
                    std::string::npos,
                "Frame index mismatch");
        for (int i = 0; i < count; i++) {
            int id = 0;
            xyz >> species;
            vectorIn(xyz, v.r[i]);
            vectorIn(xyz, v.bead[i]);
            xyz >> id;
            require(xyz && id == i + 1 && species == "X" && finite(v.r[i]) && finite(v.bead[i]) &&
                        extent(v.r[i]) < 100. && extent(v.bead[i]) < 100.,
                    "Invalid frame coordinates");
        }
        rows.push_back(v);
    }
    auto expected = stage == Feed ? (block == 0 ? 1 : 10)
                    : stage == Quench
                        ? 30
                        : ((block == 0) && (stage == Search || stage == Quantum || stage == Hot) ? 11 : 10);
    require(int(rows.size()) == expected, "Incomplete frame block");
    xyz >> std::ws;
    require(xyz.eof(), "Unexpected frame data");
    return rows;
}

struct Timeline {
    fs::path root;
    Plan plan;
    std::array<std::vector<Observation>, Stages> page;
    std::array<int, Stages> loaded{};
    int latest = -1;
    Batch source;
    bool complete = false;
    Measurements material{};
    explicit Timeline(fs::path dir)
        : root(std::move(dir)), plan(getPlan(root)),
          source(combine({root / "input/1", root / "input/2", root / "input/3"})) {
        update();
    }
    bool update() {
        bool changed = false;
        for (int stage = 0; stage < Stages; stage++) {
            for (int &b = loaded[stage]; b < blocks[stage]; b++) {
                if (!fs::exists(root / "frames" / (key(stage, b) + ".csv")))
                    return changed;
                auto part = chunk(root, stage, b);
                auto &frames = page[stage];
                for (auto &row : part) {
                    const int stride = stage == Feed     ? 50
                                       : stage == Search ? 100
                                       : stage == Quench ? 20
                                                         : 10;
                    const int skips = stage == Quench || stage >= P12 ? 1 : 0;
                    require(row.index == stride * (int(frames.size()) + skips), "Unexpected frame step");
                    frames.push_back(std::move(row));
                }
                latest = stage;
                changed = true;
            }
        }
        if (!complete && fs::is_regular_file(root / "summary.json")) {
            material = measure(root);
            complete = true;
            changed = true;
        }
        return changed;
    }
};
} // namespace layers
