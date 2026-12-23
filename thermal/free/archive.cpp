#include "session.hpp"
#include "../storage.hpp"

namespace vacuum {
static_assert(sizeof(axvc_frame) == 4760 && sizeof(axvc_info) == 1768 && sizeof(Event) == 72 &&
              sizeof(State) == 4632 && std::is_trivially_copyable_v<State>);
static constexpr size_t limitBytes = 48000000;

void Session::write(const fs::path &path) const {
    require(path.extension() == ".axu", "Use a new .axu filename");
    Checkpoint stream;
    stream.data = "AXVC0001";
    stream.data.reserve(12 + sizeof(info) + sizeof(State) * (1 + frames.size()) + sizeof(Event) * events.size());
    stream.put(info);
    stream.put(before());
    for (auto &e : events)
        stream.put(e);
    for (auto &x : frames)
        stream.put(restore(x));
    stream.put(stream.checksum(stream.data.size()));
    require(stream.data.size() <= limitBytes, "Oversized vacuum archive");
    storage::publish(path, stream.data);
}

std::unique_ptr<Session> Session::read(const fs::path &path) {
    Checkpoint stream;
    stream.data = readSmall(path, limitBytes);
    const auto size = stream.data.size();
    require(stream.data.starts_with("AXVC0001") && size > 12, "Invalid AXU recording");
    stream.cursor = size - 4;
    require(stream.get<u32>() == stream.checksum(size - 4), "Damaged AXU recording");
    stream.cursor = 8;
    auto d = stream.get<axvc_info>();
    validate(d);
    const size_t n = 1 + d.elapsed_fs / AXVC_FRAME_FS;
    require(size == 12 + sizeof(d) + sizeof(State) * (1 + n) + sizeof(Event) * d.hits, "Bad recording size");
    State initial = stream.get<State>();
    require(!initial.time && !initial.heat && !initial.work, "Invalid initial frame");
    auto s = std::make_unique<Session>(d, initial);
    s->frames.clear();
    s->frames.reserve(n);
    std::vector<Event> all;
    for (u32 j = 0; j < d.hits; ++j) {
        Event e = stream.get<Event>();
        checkHit(e.hit);
        require((!j || all.back().hit.time_fs <= e.hit.time_fs) && e.hit.time_fs <= d.elapsed_fs &&
                    std::abs(e.hit.work_K) < 1.e6 && norm(e.priorVelocity) < .3 &&
                    std::abs(e.priorWork) < 1.e9, "Invalid impulse record");
        all.push_back(e);
    }
    for (size_t j = 0; j < n; ++j) {
        State x = stream.get<State>();
        checkState(x);
        require(x.time == j * AXVC_FRAME_FS && x.heat <= s->body.heat + 1.e-7 &&
                    (j && s->body.time < d.plan.release_fs ? true : x.heat == s->body.heat),
                "Invalid timeline or heat transfer");
        size_t first = s->events.size(), last = first;
        while (last < all.size() && all[last].hit.time_fs == x.time)
            ++last;
        State base = x;
        for (size_t k = last; k > first; --k) {
            const auto &e = all[k - 1];
            base.v[e.hit.molecule - 1] = e.priorVelocity;
            base.work = e.priorWork;
        }
        require(base.work == s->body.work && (j || !std::memcmp(&base, &initial, sizeof(base))),
                "Inconsistent frame or work");
        s->body = Body(base, s->kernel);
        for (size_t k = first; k < last; ++k) {
            const auto &e = all[k];
            const int i = int(e.hit.molecule) - 1;
            const double before = s->body.work;
            require(norm(e.priorVelocity - s->body.v[i]) < 1.e-14 &&
                        std::abs(before - e.priorWork) < 1.e-8, "Unexpected velocity before impact");
            s->body.impulse(i, input(e.hit.delta_m_s) * 1.e-5);
            require(std::abs(s->body.work - before - e.hit.work_K) < 1.e-8, "Invalid impulse work");
            s->events.push_back(e);
        }
        for (int i = 0; i < count; ++i)
            require(norm(s->body.v[i] - x.v[i]) < 1.e-14, "Unexpected velocity after impact");
        require(std::abs(s->body.work - x.work) < 1.e-8, "Invalid work ledger");
        static_cast<State &>(s->body) = x;
        s->frames.push_back(s->reading());
    }
    s->info = d;
    return s;
}
} // namespace vacuum
