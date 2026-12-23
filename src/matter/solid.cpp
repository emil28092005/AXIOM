#include "window.hpp"
#include <QFileDialog>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QCoreApplication>
#include <QSaveFile>
#include <QStandardPaths>
#include <QRandomGenerator>
#include <QTextStream>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace matter {
Window::Solid::Frame Window::readSolid(ax_cryo *q, int sweep) {
    Solid::Frame r;
    r.at = sweep;
    auto &s = r.state;
    check(ax_cryo_observe(q, &s));
    std::vector<ax_vec> full(32 * s.beads);
    check(ax_cryo_read(q, full.data(), uint32_t(full.size())));
    for (unsigned b = 0; b < s.beads; b += std::max(1u, s.beads / 32)) {
        for (int i = 0; i < 32; ++i)
            r.points.push_back(full[i * s.beads + b]);
    }
    std::array<ax_vec, 9 * 13> waves{};
    for (int h = -4; h <= 4; h++)
        for (int l = -6; l <= 6; l++)
            waves[(h + 4) * 13 + l + 6] = {double(h), double(h), double(l)};
    check(ax_cryo_scatter(q, waves.data(), r.diffraction.data(), waves.size()));
    r.diffraction[4 * 13 + 6] = 0.; // direct beam stop
    return r;
}
// The first cell evolves on screen. Prepare the other seven independently
// while the user watches the first recombination and the cluster calculation.
void Window::prepareCells() {
    if (preparation.valid() &&
        preparation.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
        return;
    cancelPreparation = std::make_shared<std::atomic_bool>(false);
    preparation = std::async(std::launch::async, [cancel = cancelPreparation] {
        Sources cells{};
        for (int i = 1; i < AX_CELLS; ++i) {
            if (*cancel)
                return Sources{};
            auto &cell = cells[i];
            recombine(cell, 31 + i);
            ax_config cfg{};
            check(ax_defaults(AX_HYDROGEN, AX_CLOUD, 8, &cfg));
            cfg.seed = i;
            cfg.temperature = 410;
            cfg.box *= .88;
            Handle w(ax_confine(&cell.gas, &cfg), ax_destroy);
            if (!w)
                throw std::runtime_error(ax_error());
            auto pairing = [&]() {
                uint32_t count = 0;
                ax_hpair pairs[AX_MAX_H_PAIRS]{};
                check(ax_pairs(w.get(), pairs, AX_MAX_H_PAIRS, &count));
                std::vector<std::pair<uint32_t, uint32_t>> ids;
                for (uint32_t j = 0; j < count; ++j)
                    if (pairs[j].bound)
                        ids.emplace_back(pairs[j].first, pairs[j].second);
                return ids;
            };
            if (!pairing().empty())
                throw std::runtime_error("В исходной ячейке уже есть пары");
            check(ax_bath(w.get(), 300, 7));
            for (int block = 0; block < 62; ++block) {
                if (*cancel)
                    return Sources{};
                check(ax_step(w.get(), 250));
            }
            auto formed = pairing();
            if (formed.size() != 4)
                throw std::runtime_error("Не все атомы собрались в пары");
            check(ax_bath(w.get(), 300, 0));
            for (int step = 0; step < 5250; ++step) {
                if (*cancel)
                    return Sources{};
                check(ax_step(w.get(), 1));
                if (pairing() != formed)
                    throw std::runtime_error("Пара распалась в изоляции");
            }
            cell.bytes = save(w.get());
        }
        return cells;
    });
}
void Window::startSolid(bool fromWorld, uint64_t seed) {
    const bool realGas = journey == 5;
    stop();
    help = spinning = false;
    drag = None;
    if (ground.running)
        switchGround();
    solid.fromWorld = fromWorld;
    solid.labels = realGas;
    solid.sources = {};
    if (realGas) {
        if (!preparation.valid())
            throw std::runtime_error("Нет рассчитанных исходных ячеек");
        solid.sources = preparation.get();
        auto &first = solid.sources[0];
        first.bytes = sim.at().bytes;
        first.gas = origin.gas;
        for (auto &t : origin.log)
            if (t.photon.emission)
                first.photons.at(t.photon.proton - 1) = t.photon;
    }
    restartSolid(seed);
}
void Window::startGrowth() {
    startSolid(false, QRandomGenerator::system()->generate());
    grow();
}
void Window::grow() {
    auto &b = solid;
    if (b.current + 1 != int(b.trace.size())) {
        alert("Вернитесь к последней выборке [End]");
        return;
    }
    if (b.running)
        switchSolid();
    if (b.trace.size() > 4700) {
        alert("Сохраните образец в AXQ и откройте его для продолжения.");
        return;
    }
    journey = 0;
    b.pressure = -1;
    b.ramp = -1;
    b.volumePlot = false;
    const int room = (5000 - int(b.trace.size())) / 280;
    b.goal = b.growth.begin(b.total, std::min(12, room));
    b.running = b.scheduled = true;
    update();
}
int Window::growthDemo(const QString &path) {
    resize(1400, 890);
    bool ok = false;
    uint64_t seed = qEnvironmentVariable("AXIOM_GROW_SEED").toULongLong(&ok);
    if (!ok)
        seed = 7;
    startSolid(false, seed);
    grow();
    auto snap = [&](QString label) {
        solid.dirty = true;
        mouse = {-100, -100};
        saveScreenshot(path + "/" + label + ".png");
        if (!fatal.isEmpty())
            throw std::runtime_error(fatal.toStdString());
    };
    snap("initial");
    while (solid.running) {
        int goal = solid.goal;
        stepSolid();
        finishSolid();
        if (solid.total == goal)
            snap(QString::number(solid.total));
    }
    if (solid.growth.stage != Growth::Confirmed && solid.growth.stage != Growth::Limit)
        throw std::runtime_error("Missing stopping decision");
    saveQuantum(path + "/cold.axq");
    saveSolid(path + "/growth.csv");
    resize(1060, 730);
    snap("small");
    std::fprintf(stderr, "Growth: seed %llu, cycles %d, confirmed %d, sweeps %d\n", (unsigned long long)seed,
                 solid.growth.cycle, solid.growth.stage == Growth::Confirmed, solid.total);
    return 0;
}
void Window::newSolidPoint(const QByteArray &bytes) {
    auto q = std::shared_ptr<ax_cryo>(ax_cryo_load(bytes.constData(), size_t(bytes.size())), ax_cryo_destroy);
    if (!q)
        throw std::runtime_error(ax_error());
    ax_cryo_config cfg{};
    check(ax_cryo_configuration(q.get(), &cfg));
    Solid next;
    next.trace.push_back(readSolid(q.get(), 0));
    next.run = std::move(q);
    next.seed = cfg.seed;
    next.temperature = cfg.temperature;
    next.visible = true;
    next.loaded = bytes;
    next.goal = 250;
    if (solid.pending.valid())
        finishSolid();
    solid = std::move(next);
    notice.clear();
    spinning = help = false;
    drag = None;
    update();
}
void Window::saveQuantum(const QString &path) const {
    if (!solid.run || solid.pending.valid() || solid.current + 1 != int(solid.trace.size()))
        throw std::runtime_error("Для сохранения образца вернитесь к последней выборке [End]");
    QByteArray bytes(qsizetype(ax_cryo_save_size(solid.run.get())), Qt::Uninitialized);
    check(ax_cryo_save(solid.run.get(), bytes.data(), size_t(bytes.size())));
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
        throw std::runtime_error("Не удалось записать образец");
}
void Window::exportQuantum(bool play) {
    if (solid.current + 1 != int(solid.trace.size())) {
        alert("Вернитесь к последней выборке [End]");
        return;
    }
    if (solid.running)
        switchSolid();
    auto path = QFileDialog::getSaveFileName(
        this, play ? "Сохранить образец для игры" : "Сохранить образец для продолжения",
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/AXIOM-H2.axq",
        "AXIOM (*.axq)");
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += ".axq";
    saveQuantum(path);
    if (play) {
        auto script = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../ports/godot/play.sh");
        auto info = QFileInfo(script);
        if (!info.isExecutable() ||
            !QProcess::startDetached(script, {"--crystal", QFileInfo(path).absoluteFilePath()}))
            throw std::runtime_error("Образец сохранён. Проверьте наличие ports/godot/play.sh.");
        alert("Образец сохранён. Запуск «Дифракции»");
    } else
        alert("Полное состояние расчёта сохранено");
}
void Window::restartSolid(uint64_t seed) {
    if (!solid.loaded.isEmpty() && seed == solid.seed) {
        auto sources = solid.sources;
        bool labels = solid.labels;
        newSolidPoint(solid.loaded);
        solid.sources = std::move(sources);
        solid.labels = labels;
        return;
    }
    auto &b = solid;
    if (b.pending.valid())
        finishSolid();
    const auto root = QFileInfo(Session::sample("hydrogen")).dir();
    std::vector<Handle> sources;
    std::array<const ax_world *, 8> refs{};
    std::array<ax_plasma, 8> gas{};
    bool labeled = true;
    for (int i = 0; i < 8; i++) {
        auto &cell = b.sources[i];
        if (!b.labels) {
            QFile f(root.filePath(QString("feed/%1.axm").arg(i)));
            if (!f.open(QIODevice::ReadOnly) || f.size() != 536)
                throw std::runtime_error("Не удалось открыть исходную ячейку водорода");
            cell.bytes = f.readAll();
            recombine(cell, 31 + i);
            if (!i && b.fromWorld) {
                if (cell.bytes != sim.at().bytes) {
                    labeled = false;
                    cell.photons = {};
                    cell.gas = {};
                }
                cell.bytes = sim.at().bytes;
            }
        }
        auto w = empty();
        restore(w.get(), cell.bytes);
        refs[i] = w.get();
        sources.push_back(std::move(w));
        gas[i] = cell.gas;
    }
    ax_cryo_config cfg{16, 0, seed, .0315, 60};
    auto q = std::shared_ptr<ax_cryo>(ax_cryo_create(&cfg, refs.data(), labeled ? gas.data() : nullptr),
                                      ax_cryo_destroy);
    if (!q)
        throw std::runtime_error(ax_error());
    auto first = readSolid(q.get(), 0);
    Solid fresh;
    fresh.run = std::move(q);
    fresh.seed = seed;
    fresh.fromWorld = b.fromWorld;
    fresh.labels = b.labels;
    fresh.sources = b.sources;
    fresh.visible = fresh.running = fresh.scheduled = true;
    fresh.trace.push_back(std::move(first));
    b = std::move(fresh);
    notice.clear();
    update();
}
void Window::closeSolid() {
    journey = 0;
    solid.running = solid.visible = false;
    if (solid.pending.valid())
        finishSolid();
    solid = Solid{};
    notice.clear();
    refresh();
}
void Window::switchSolid() {
    auto &b = solid;
    if (b.running) {
        b.running = false;
        finishSolid();
    } else {
        b.current = int(b.trace.size()) - 1;
        b.dirty = true;
        if (b.total >= b.goal) {
            b.growth = {};
            b.goal = b.total + 250;
            b.scheduled = false;
            b.ramp = -1;
        }
        b.running = true;
    }
    update();
}
void Window::stepSolid() {
    auto &b = solid;
    if (b.pending.valid() || b.total >= b.goal)
        return;
    if (b.trace.size() >= 5000) {
        b.running = false;
        alert("Журнал заполнен. Сохраните данные и начните новый расчёт.");
        return;
    }
    if (b.scheduled) {
        int elapsed = b.total - b.growth.start;
        double t = elapsed < 250 ? 60 : elapsed < 800 ? 35 : elapsed < 1800 ? 27 : 21;
        if (t != b.temperature || (b.growth.active() && (elapsed == 0 || elapsed == 2300))) {
            check(ax_cryo_bath(b.run.get(), t));
            b.temperature = t;
        }
    }
    const int phase = b.ramp < 0 ? -1 : b.total - b.ramp;
    b.pending = std::async(std::launch::async, [q = b.run, total = b.total, target = b.pressure, phase] {
        ax_volume_stats volumes{};
        if (phase == 0 || phase == 200 || phase == 600) {
            ax_cryo_config cfg{};
            check(ax_cryo_configuration(q.get(), &cfg));
            check(ax_cryo_bath(q.get(), phase == 0 ? 12 : phase == 200 ? 6 : 4.2));
            unsigned requested = phase == 0 ? 64 : phase == 200 ? 128 : 256;
            while (cfg.beads < requested) {
                check(ax_cryo_refine(q.get()));
                cfg.beads *= 2;
            }
        }
        if (target >= 0)
            check(ax_cryo_isobaric(q.get(), 10, target, .042, &volumes));
        else
            check(ax_cryo_run(q.get(), 10));
        auto frame = readSolid(q.get(), total + 10);
        frame.volume = volumes;
        frame.target = target;
        return frame;
    });
}
void Window::finishSolid() {
    auto &b = solid;
    if (!b.pending.valid())
        return;
    b.trace.push_back(b.pending.get());
    b.current = int(b.trace.size()) - 1;
    b.total = b.trace.back().at;
    b.temperature = b.trace.back().state.temperature;
    b.dirty = true;
    if (b.total >= b.goal && b.growth.active())
        b.goal = b.growth.observe(b.trace, b.total);
    if (b.total >= b.goal)
        b.running = false;
    update();
}
void Window::tickSolid() {
    auto &b = solid;
    if (b.pending.valid() && b.pending.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready)
        finishSolid();
    if (b.running && !b.pending.valid())
        stepSolid();
    if (journey == 6 && b.total >= 2300) {
        journey = 0;
        if (testingJourney) {
            auto &state = b.trace.back().state;
            std::array<int, 65> p{}, e{};
            for (int i = 0; i < 64; i++) {
                p.at(state.proton[i])++;
                e.at(state.electron[i])++;
            }
            bool ids = true;
            double photons = 0., heat = 0.;
            for (const auto &cell : b.sources) {
                auto src = empty();
                restore(src.get(), cell.bytes);
                ax_stats status{};
                check(ax_observe(src.get(), &status));
                ids &= status.steps == 20750 && status.domains == 4 && cell.gas.emitted == 8;
                photons += cell.gas.radiated_eV;
                heat += status.heat;
            }
            ids &= std::abs(photons - 926.290346) < 1e-5 && std::abs(heat + 140.73514) < 1e-5;
            std::fprintf(stderr, "All 8 source cells recomputed: light %.9f eV, heat %.9f eV\n", photons,
                         heat);
            for (int i = 1; i <= 64; ++i)
                ids &= p[i] == 1 && e[i] == 1;
            std::fprintf(stderr, "Periodic sample: 32 H2 / 8 cells, 21 K, I111=%.6f Q6=%.6f, lineage=%d\n",
                         state.bragg, state.q6, int(ids));
            QCoreApplication::exit(ids && state.bragg > .43 && state.q6 > .36 && fatal.isEmpty() ? 0 : 2);
        }
    }
}
void Window::coolSolid(double temperature, bool refine) {
    auto &b = solid;
    if (b.running)
        switchSolid();
    journey = 0;
    if (refine)
        check(ax_cryo_refine(b.run.get()));
    else
        check(ax_cryo_bath(b.run.get(), temperature));
    b.scheduled = false;
    b.growth = {};
    b.ramp = -1;
    b.pressure = -1;
    b.temperature = temperature;
    b.goal = b.total + (refine ? 400 : 900);
    b.current = int(b.trace.size()) - 1;
    b.dirty = true;
    b.running = true;
    update();
}
void Window::browseSolid(int index) {
    if (solid.running)
        switchSolid();
    solid.current = std::clamp(index, 0, int(solid.trace.size()) - 1);
    solid.dirty = true;
    update();
}
void Window::saveSolid(QString path, bool xyz) const {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        throw std::runtime_error(f.errorString().toStdString());
    QTextStream out(&f);
    out.setLocale(QLocale::c());
    out.setRealNumberPrecision(16);
    if (!xyz)
        out << "total_sweeps,stage_sweeps,temperature_K,density_per_A3,seed,beads,bragg,q6,energy_K,kinetic_"
               "K,thermo_K,pressure_MPa,radius_A,moves,bridges,target_MPa,molar_cm3,volume_moves,limited\n";
    for (auto &frame : solid.trace) {
        auto &q = frame.state;
        if (!xyz) {
            out << frame.at << ',' << q.sweeps << ',' << q.temperature << ',' << frame.density() << ','
                << solid.seed << ',' << q.beads << ',' << q.bragg << ',' << q.q6 << ','
                << q.kinetic_K + q.potential_K << ',' << q.kinetic_K << ',' << q.thermo_K << ','
                << q.pressure_MPa << ',' << q.radius_A << ',' << q.moves << ',' << q.bridges << ',';
            if (frame.target >= 0)
                out << frame.target;
            out << ',' << frame.molar() << ',' << frame.volume.accepted << ',' << frame.volume.limited
                << '\n';
        } else {
            out << "32\nLattice=\"" << q.box << " 0 0 0 " << q.box << " 0 0 0 " << q.box
                << "\" Properties=species:S:1:pos:R:3:protons:I:2:captures:I:2 role=para-H2_centroid sweeps="
                << frame.at << " temperature=" << q.temperature << '\n';
            for (int i = 0; i < 32; ++i) {
                auto a = q.centroid[i];
                out << "X " << a.x << ' ' << a.y << ' ' << a.z << ' ' << q.proton[2 * i] << ' '
                    << q.proton[2 * i + 1] << ' ' << q.electron[2 * i] << ' ' << q.electron[2 * i + 1]
                    << '\n';
            }
        }
    }
    out.flush();
    if (out.status() != QTextStream::Ok || !f.commit())
        throw std::runtime_error("Не удалось записать траекторию");
}
void Window::exportSolid(bool xyz) {
    if (solid.running)
        switchSolid();
    QString suffix = xyz ? "xyz" : "csv";
    auto path = QFileDialog::getSaveFileName(
        this, xyz ? "Центры и исходные номера" : "Измерения",
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/AXIOM-crystal." + suffix,
        suffix.toUpper() + " (*." + suffix + ")");
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += "." + suffix;
    saveSolid(path, xyz);
    alert("Данные сохранены");
}
} // namespace matter
