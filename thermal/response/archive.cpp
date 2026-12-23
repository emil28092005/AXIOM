#include "session.hpp"
#include "../storage.hpp"
namespace response {
static_assert(sizeof(axrp_info) == 1792 && sizeof(axrp_impulse) == 40 && sizeof(axrp_frame) == 9296);
static constexpr size_t limitBytes = 24000000;

void Session::write(const fs::path &path) const {
    // The snapshots carry all paths for both arms and the unperturbed
    // starting geometry. Full trajectories retain centroid data at each fs.
    require(path.extension() == ".axj", "Use a new .axj filename");
    Checkpoint stream;
    stream.data = "AXRJ0001";
    stream.put(info);
    for (auto &row : source.r)
        stream.put(row);
    for (auto &x : hits)
        stream.put(x);
    for (auto &x : record)
        stream.put(x);
    for (auto &arm : engine->pair) {
        for (auto &row : arm.r)
            stream.put(row);
        for (auto &row : arm.v)
            stream.put(row);
    }
    stream.put(stream.checksum(stream.data.size()));
    const auto &bytes = stream.data;
    require(bytes.size() <= limitBytes, "Oversized response archive");
    storage::publish(path, bytes);
}

std::unique_ptr<Session> Session::read(const fs::path &path, int threads) {
    Checkpoint stream;
    stream.data = readSmall(path, limitBytes);
    size_t size = stream.data.size();
    require(stream.data.starts_with("AXRJ0001") && size > 12, "Invalid AXJ recording");
    stream.cursor = size - 4;
    require(stream.get<u32>() == stream.checksum(size - 4), "Damaged recording");
    stream.cursor = 8;
    auto d = stream.get<axrp_info>();
    parameters(d.seed, int(d.substeps), threads);
    require(d.impulses <= AXRP_MAX_IMPULSES && d.elapsed_fs <= AXRP_MAX_FS && d.beads >= 16 &&
                d.beads <= 256 && std::has_single_bit(d.beads) && between(d.initial_temperature_K, 4., 60.),
            "Recording outside limits");
    require(size == 12 + sizeof(d) + 5 * d.beads * sizeof(Sites) + d.impulses * sizeof(axrp_impulse) +
                        (1 + d.elapsed_fs) * sizeof(axrp_frame),
            "Recording length mismatch");
    Source source{internal(d.box), d.initial_temperature_K, Paths(d.beads), d.input_crc32};
    for (auto &row : source.r)
        row = stream.get<Sites>();
    auto s = std::make_unique<Session>(std::move(source), d, d.seed, d.substeps, threads);
    auto initial = s->record.front();
    u32 last = 0;
    for (u32 j = 0; j < d.impulses; j++) {
        auto hit = stream.get<axrp_impulse>();
        auto v = norm(internal(hit.delta_m_s));
        require(hit.time_fs >= last && hit.time_fs <= d.elapsed_fs && hit.molecule >= 1 &&
                    hit.molecule <= count && v > 0 && v <= 2000. + 1.e-9 && std::abs(hit.work_eV) < 10.,
                "Invalid impulse record");
        last = hit.time_fs;
        s->hits.push_back(hit);
    }
    size_t events = 0;
    double injected = 0.;
    s->record.resize(1 + d.elapsed_fs);
    for (u32 j = 0; j <= d.elapsed_fs; j++) {
        auto frame = stream.get<axrp_frame>();
        while (events < s->hits.size() && s->hits[events].time_fs == j)
            injected += s->hits[events++].work_eV;
        require(frame.time_fs == j && frame.impulses == events && frame.work_eV == injected,
                "Invalid impulse timeline");
        for (int k : {0, 1}) {
            const auto &a = frame.arm[k];
            require(between(a.kinetic_eV, 0., 500.) && between(a.spring_eV, 0., 500.) &&
                        between(a.potential_eV, -100., 500.) && std::abs(a.residual_eV) < 1. &&
                        std::abs(total(a) - s->initial - (k ? injected : 0.) - a.residual_eV) < 1.e-9,
                    "Inconsistent Hamiltonian");
            for (int i = 0; i < count; i++) {
                require(extent(internal(a.position[i])) <= 200. && finite(internal(a.position[i])) &&
                            extent(internal(a.velocity[i])) < 1. && finite(internal(a.velocity[i])),
                        "Invalid recorded centroid");
                if (!j)
                    require(norm(internal(a.position[i]) - internal(initial.arm[k].position[i])) < 1.e-10,
                            "Foreign starting positions");
            }
        }
        s->record[j] = frame;
    }
    s->info = d;
    s->work = injected;
    auto &e = *s->engine;
    for (auto &arm : e.pair) {
        for (auto &row : arm.r)
            row = stream.get<Sites>();
        for (auto &row : arm.v)
            row = stream.get<Sites>();
    }
    checkState(e);
    e.forces();
    auto actual = s->current();
    const auto &end = s->record.back();
    for (int k : {0, 1}) {
        auto &a = actual.arm[k];
        auto &b = end.arm[k];
        require(std::abs(a.kinetic_eV - b.kinetic_eV) < 1.e-9 &&
                    std::abs(a.potential_eV - b.potential_eV) < 1.e-9 &&
                    std::abs(a.spring_eV - b.spring_eV) < 1.e-9,
                "Final path energy mismatch");
        for (int i = 0; i < count; i++)
            require(norm(internal(a.position[i]) - internal(b.position[i])) < 1.e-10 &&
                        norm(internal(a.velocity[i]) - internal(b.velocity[i])) < 1.e-10,
                    "Final path centroid mismatch");
    }
    return s;
}
} // namespace response
