#include "workshop.h"
#include "field.h"
#include <numbers>
namespace chem {
const std::vector<Preset> &presets() {
    static auto library = []() {
        constexpr double k = .631;
        Atoms ring;
        for (double d : {1.396, 2.481})
            for (int i = 0; i < 6; ++i) {
                double a = std::numbers::pi * i / 3;
                ring.push_back({d < 2 ? 2 : 0, {d * std::cos(a), d * std::sin(a), 0}});
            }
        return std::vector<Preset>{
            {"Этанол",
             {{2, {-.755, -.175, 0}},
              {2, {.755, -.175, 0}},
              {4, {1.235, 1.17, 0}},
              {0, {2.197, 1.184, 0}},
              {0, {-1.116, -1.21, 0}},
              {0, {-1.116, .343, .895}},
              {0, {-1.116, .343, -.895}},
              {0, {1.117, -.69, .888}},
              {0, {1.117, -.69, -.888}}},
             2},
            {"Вода", {{4, {0, .25, 0}}, {0, {-.757, -.337, 0}}, {0, {.757, -.337, 0}}}, 0},
            {"Вода · сжатый угол", {{4, {0, .22, 0}}, {0, {-.61, -.6, 0}}, {0, {.69, -.533, 0}}}, 0},
            {"Метан", {{2}, {0, {k, k, k}}, {0, {k, -k, -k}}, {0, {-k, -k, k}}, {0, {-k, k, -k}}}, 0},
            {"Углекислый газ", {{2}, {4, {-1.16, 0, 0}}, {4, {1.16, 0, 0}}}, 0},
            {"Аммиак",
             {{3, {0, .32, 0}}, {0, {.94, -.05, 0}}, {0, {-.47, -.05, .815}}, {0, {-.47, -.05, -.815}}},
             0},
            {"Водород", {{0, {-.38, 0, 0}}, {0, {.38, 0, 0}}}, 1},
            {"Фтороводород", {{5, {-.35, 0, 0}}, {0, {.57, 0, 0}}}, 0},
            {"Две молекулы воды",
             {{4, {-1.42, 0, 0}},
              {0, {-.46, 0, 0}},
              {0, {-1.66, .93, 0}},
              {4, {1.42, 0, 0}},
              {0, {2., -.11, .758}},
              {0, {2., -.11, -.758}}},
             0},
            {"Бензол", ring, 0},
            {"Сборка воды", {{4}, {0, {-1.53, -1.15, .08}}, {0, {1.65, -.98, -.08}}}, 0},
            {"Плоский аммиак",
             {{3}, {0, {1, 0, 0}}, {0, {-.5, .8660254037844386, 0}}, {0, {-.5, -.8660254037844386, 0}}},
             0},
            {"Линейная вода", {{4}, {0, {-1, 0, 0}}, {0, {1, 0, 0}}}, 0},
            {"Пустая сцена", {}, -1}};
    }();
    return library;
}
QString symbol(int type) {
    if (type >= 6)
        return QStringList{"¹³C", "¹⁵N", "¹⁸O"}[type - 6];
    return elements[type].symbol;
}
QString formula(const Atoms &a) {
    int tally[std::size(elements)] = {};
    for (auto &atom : a)
        ++tally[atom.type];
    QString text;
    std::array indices = {2, 6, 0, 1, 5, 3, 7, 4, 8};
    if (tally[3] + tally[7] == 1 && tally[0] + tally[1] == 3 && a.size() == 4)
        indices = {3, 7, 0, 1, 2, 6, 5, 4, 8};
    for (int i : indices) {
        if (!tally[i])
            continue;
        text += symbol(i);
        if (tally[i] > 1)
            for (const auto &c : QString::number(tally[i]))
                text += QChar(0x2080 + c.digitValue());
    }
    return text;
}
V Lens::rotate(V r) const {
    double a = cos(yaw), b = sin(yaw), c = cos(pitch), d = sin(pitch);
    double z = -r[0] * b + r[2] * a;
    return {a * r[0] + b * r[2], c * r[1] - d * z, d * r[1] + c * z};
}
V Lens::inverse(V v) const {
    double a = cos(yaw), b = sin(yaw), c = cos(pitch), d = sin(pitch);
    double z = -v[1] * d + v[2] * c;
    return {a * v[0] - b * z, c * v[1] + d * v[2], b * v[0] + a * z};
}
void Lens::fit(const Atoms &a, bool home) {
    if (home) {
        yaw = -.45;
        pitch = .42;
    }
    zoom = 1;
    pan = {};
    target = {};
    span = 3.65;
    if (a.empty())
        return;
    V lo = a[0].r, hi = lo;
    for (auto &atom : a)
        for (int j = 0; j < 3; j++) {
            lo[j] = std::min(lo[j], atom.r[j] - atom.element().radius);
            hi[j] = std::max(hi[j], atom.r[j] + atom.element().radius);
        }
    target = (lo + hi) * .5;
    span = 2.1;
    for (auto &atom : a)
        span = std::max(span, 2 * ((atom.r - target).norm() + atom.element().radius));
}
void Lens::resize(QRect v) {
    viewport = v;
    px = std::min(252., std::min(.82 * v.width(), .89 * v.height()) / span) * zoom;
}
V Lens::camera(V r) const {
    return rotate(r - target) + V(pan.x() / px, -pan.y() / px, 0);
}
QPointF Lens::project(V r) const {
    V u = camera(r);
    return QPointF(viewport.x() + .5 * viewport.width() + px * u[0],
                   viewport.y() + .5 * viewport.height() - px * u[1]);
}
V Lens::at(QPointF pt, double depth) const {
    auto d =
        pt - QPointF(viewport.x() + .5 * viewport.width(), viewport.y() + .5 * viewport.height()) - pan;
    return target + inverse(V(d.x() / px, -d.y() / px, depth));
}
Workshop::Workshop() {
    load(0);
    back.clear();
    message.clear();
}
void Workshop::saveUndo() {
    if (back.size() >= 80)
        back.pop_front();
    back.push_back(*this);
    next.clear();
}
bool Workshop::apply(Geometry g, bool remember) {
    try {
        auto r = evaluate(g.atoms, g.model);
        if (remember)
            saveUndo();
        static_cast<Geometry &>(*this) = std::move(g);
        surface = std::move(r);
        if (!active())
            selected = -1;
        measure.clear();
        resetLog();
        if (spectrumReady())
            recalculateMasses();
        else {
            harmonic = {};
            lightModes.clear();
            chosen = 0;
            phase = 0;
        }
        return true;
    } catch (const std::exception &e) {
        tell(QString::fromUtf8(e.what()));
        return false;
    }
}
void Workshop::load(int preset) {
    const auto &p = presets().at(preset);
    if (apply({p.atoms, p.focus, p.name, model})) {
        tool = atoms.empty() ? Add : Move;
        graph = false;
        turning = false;
        cut = 0;
        section = false;
        moView = false;
        moOffset = 0;
        showNuclei = true;
        labels = false;
        forces = false;
        message.clear();
        lens.fit(atoms);
        if (preset == 11) {
            lens.pitch = .96;
            lens.yaw = -.23;
        }
        if (preset == 1 || preset == 2 || preset == 6 || preset == 7 || preset == 4 || preset == 10 ||
            atoms.empty())
            lens.pitch = lens.yaw = 0;
    }
}
void Workshop::undo(bool forward) {
    auto &from = forward ? next : back;
    auto &to = forward ? back : next;
    if (from.empty())
        return;
    Geometry previous = *this;
    if (apply(from.back(), false)) {
        from.pop_back();
        to.push_back(std::move(previous));
        lens.fit(atoms, false);
    }
}
void Workshop::select(int i) {
    selected = i;
    if (tool == Measure && i >= 0) {
        if (measure.size() >= 3 || std::find(measure.begin(), measure.end(), i) != measure.end())
            measure.clear();
        measure.push_back(i);
    }
}
void Workshop::erase() {
    if (!active())
        return;
    Geometry g = *this;
    g.atoms.erase(g.atoms.begin() + selected);
    g.selected = std::min(selected, int(g.atoms.size()) - 1);
    g.name = "Своя сборка";
    apply(g);
}
void Workshop::insert(V position) {
    Geometry g = *this;
    g.selected = count();
    g.atoms.push_back({element, position});
    g.name = "Своя сборка";
    apply(g);
}
bool Workshop::relocate(V pos, bool remember) {
    if (!active())
        return false;
    Geometry g = *this;
    g.atoms[selected].r = pos;
    g.atoms[selected].v = {};
    return apply(g, remember);
}
void Workshop::substitute(int type) {
    if (!active())
        return;
    Geometry g = *this;
    g.atoms[selected].type = type;
    if (g.atoms[selected].z() != atoms[selected].z())
        g.name = "Своя сборка";
    apply(g);
}
void Workshop::pin() {
    if (!active())
        return;
    Geometry g = *this;
    auto &a = g.atoms[selected];
    a.fixed = !a.fixed;
    a.v = {};
    apply(g);
}
int Workshop::electrons() const {
    int n = 0;
    for (auto &a : atoms)
        n += a.valence();
    return n;
}
int Workshop::pick(QPointF pos) const {
    int choice = -1;
    double front = -1e6;
    for (int i = 0; i < count(); ++i) {
        auto &a = atoms[i];
        double d = QLineF(lens.project(position(i)), pos).length() / lens.px;
        double radius = std::max(7. / lens.px, a.element().radius);
        if (d < radius) {
            double z = lens.camera(position(i))[2] + sqrt(radius * radius - d * d);
            if (z > front) {
                front = z;
                choice = i;
            }
        }
    }
    return choice;
}
std::vector<int> Workshop::neighbours(int idx) const {
    std::vector<int> list;
    for (int j = 0; j < count(); ++j)
        if (j != idx)
            list.push_back(j);
    std::sort(list.begin(), list.end(), [&](int i, int j) {
        return (atoms[i].r - atoms[idx].r).norm() < (atoms[j].r - atoms[idx].r).norm();
    });
    return list;
}
bool Workshop::displayBond(const Atoms &a, const Result &r, int i, int j) {
    // Wiberg indices alone can remain large during restricted dissociation.
    // Use a generous limit based on single-bond covalent radii as a visual guard.
    static constexpr double radii[] = {0, .31, 0, 0, 0, 0, .76, .71, .66, .57};
    double d = (a[i].r - a[j].r).norm();
    return r.order(i, j) > .28 && d < 1.45 * (radii[a[i].z()] + radii[a[j].z()]) + .12;
}
std::vector<Ball> Workshop::scene() const {
    std::vector<Ball> balls;
    for (int i = 0; i < count(); i++) {
        auto &a = atoms[i];
        auto p = lens.camera(position(i));
        QColor c(a.element().color);
        balls.push_back({float(p[0]), float(p[1]), float(p[2]), float(a.element().radius), c.redF(),
                         c.greenF(), c.blueF(), float(i)});
    }
    for (int i = 0; i < count(); ++i)
        for (int j = 0; j < i; ++j) {
            if (!displayBond(atoms, surface, i, j))
                continue;
            double order = surface.order(i, j);
            int n = order > 2.5 ? 3 : order > 1.55 ? 2 : 1;
            for (int k = 0; k < n && balls.size() < 192; k++)
                balls.push_back({float(i), float(j), float((k - .5 * (n - 1)) * .155),
                                 n > 1 ? .057f : .088f, 0, 0, 0, -1});
        }
    return balls;
}
void Workshop::resetLog(bool minimization) {
    stop();
    optimizer.clear();
    search = minimization;
    log.clear();
    alternative.clear();
    pendingChoice = -1;
    saddleEnergy.reset();
    record(0);
}
void Workshop::record(double time) {
    log.push_back({atoms, time, surface.energy, kinetic(atoms), surface.maxForce(atoms),
                   surface.dipole.norm(), stepSize, friction});
    if (log.size() > historyLimit) {
        log.pop_front();
        if (!alternative.empty() && alternative.back().time <= log.front().time)
            alternative.clear();
    }
    current = log.size() - 1;
}
void Workshop::truncate() {
    if (int(log.size()) > current + 1) {
        alternative = log;
        while (int(log.size()) > current + 1)
            log.pop_back();
        tell("Новый запуск  ·  прежняя траектория доступна в «Вариантах»");
    }
}
void Workshop::seek(int index) {
    stop();
    try {
        index = std::clamp(index, 0, int(log.size()) - 1);
        auto &f = log[index];
        auto r = evaluate(f.atoms, model);
        if (std::abs(r.energy - f.u) > 1.e-5)
            throw std::runtime_error("Энергия кадра не совпала с расчётом");
        atoms = f.atoms;
        surface = std::move(r);
        current = index;
        stepSize = f.dt;
        friction = f.gamma;
        optimizer.clear();
        graph = true;
        if (!spectrumReady()) {
            harmonic = {};
            lightModes.clear();
        }
    } catch (const std::exception &e) {
        tell(QString::fromUtf8(e.what()));
    }
}
void Workshop::relax() {
    if (busy()) {
        stop();
        return;
    }
    oscillate = false;
    if (atoms.empty()) {
        tell("Сначала добавь атомы");
        return;
    }
    if (surface.maxForce(atoms) < Minimizer::tolerance) {
        tell("Силы на свободных ядрах уже малы");
        return;
    }
    saveUndo();
    for (auto &a : atoms)
        a.v = {};
    resetLog(true);
    graph = true;
    motion = Relaxing;
}
void Workshop::play() {
    if (busy()) {
        stop();
        return;
    }
    oscillate = false;
    if (atoms.empty()) {
        tell("Сначала добавь атомы");
        return;
    }
    if (search)
        resetLog();
    graph = true;
    motion = Running;
}
void Workshop::advance() {
    if (atoms.empty()) {
        stop();
        return;
    }
    try {
        if (motion == Replay) {
            if (current + 1 >= int(log.size())) {
                stop();
                return;
            }
            int next = current + 1;
            seek(next);
            if (next == current && current + 1 < int(log.size()))
                motion = Replay;
            return;
        }
        if (motion == Analyzing) {
            harmonic.nextColumn();
            if (harmonic.ready()) {
                stop();
                recalculateMasses();
                choose(std::max(0, pendingChoice));
                pendingChoice = -1;
                if (saddleEnergy) {
                    tell("После смещения   ·   ΔU  " +
                         QString::number(surface.energy - *saddleEnergy, 'f', 4) + " эВ");
                    saddleEnergy.reset();
                }
            }
            return;
        }
        if (motion == Relaxing) {
            bool changed = optimizer.step(atoms, surface, model);
            if (changed)
                record(0);
            if (!changed || surface.maxForce(atoms) < Minimizer::tolerance) {
                bool follow = afterRelax;
                stop();
                if (follow) {
                    vibrate();
                    return;
                }
                tell(QString("Силы ниже 0,0007 эВ/Å   ·   %1 шагов").arg(current));
            } else if (current >= 350) {
                stop();
                tell("Лимит 350 шагов. Проверь остаточную силу");
            }
        } else {
            if (search)
                resetLog();
            double t = log[current].time;
            integrator.advance(atoms, surface, model, stepSize, friction);
            truncate();
            record(t + stepSize);
        }
        graph = true;
    } catch (const std::exception &e) {
        stop();
        tell(QString::fromUtf8(e.what()));
    }
}
void Workshop::warm(double temp) {
    try {
        Geometry g = *this;
        thermalize(g.atoms, temp, 403);
        if (apply(g))
            graph = true;
    } catch (const std::exception &e) {
        tell(QString::fromUtf8(e.what()));
    }
}
void Workshop::impulse(V velocity) {
    if (!active())
        return;
    if (atoms[selected].fixed) {
        tell("Сначала открепи атом");
        return;
    }
    Geometry g = *this;
    g.atoms[selected].v = g.atoms[selected].v + velocity;
    if (apply(g))
        graph = true;
}
void Workshop::switchModel(int level) {
    if (model == level)
        return;
    Geometry g = *this;
    g.model = level;
    if (apply(g))
        tell("Силы пересчитаны при тех же координатах");
}
} // namespace chem

namespace chem {
int Workshop::orbital() const {
    if (!moView || surface.levels.empty())
        return -1;
    return std::clamp(surface.homo + moOffset, 0, int(surface.levels.size() - 1));
}
std::vector<float> Workshop::field() const {
    auto data = fieldData(atoms, surface, model, orbital());
    auto origin = lens.at(QRectF(lens.viewport).center(), 0) / bohr;
    for (int i = 0; i < 3; i++) {
        data[i] = (origin[i] - data[16 + i]) / data[20 + i];
        V unit;
        unit[i] = 1.;
        auto d = lens.inverse(unit) / bohr;
        for (int j = 0; j < 3; j++)
            data[4 + i * 4 + j] = d[j] / data[20 + j];
    }
    data[3] = cut;
    return data;
}
const Result *Workshop::otherSurface() {
    if (compared != atoms || comparedLevel != model) {
        compared = atoms;
        comparedLevel = model;
        comparison.reset();
        try {
            comparison = evaluate(atoms, 3 - model);
        } catch (const std::exception &) { /* The other model may not converge. */
        }
    }
    return comparison ? &*comparison : nullptr;
}
} // namespace chem

namespace chem {
void Workshop::vibrate() {
    if (busy()) {
        stop();
        return;
    }
    if (atoms.size() < 2) {
        tell("Нужно хотя бы два атома");
        return;
    }
    for (auto &a : atoms)
        if (a.fixed) {
            tell("Открепи все атомы для свободных колебаний");
            return;
        }
    if (surface.maxForce(atoms) >= Minimizer::tolerance) {
        relax();
        afterRelax = motion == Relaxing;
        return;
    }
    if (spectrumReady()) {
        choose(chosen);
        return;
    }
    harmonic.begin(atoms, model);
    motion = Analyzing;
}
void Workshop::recalculateMasses() {
    bool wasHeavy = false;
    Atoms light = atoms;
    for (auto &a : light) {
        int before = a.type;
        if (a.type == 1)
            a.type = 0;
        if (a.type >= 6)
            a.type -= 4;
        if (before != a.type)
            wasHeavy = true;
    }
    lightModes.clear();
    if (wasHeavy) {
        harmonic.diagonalize(light);
        lightModes = harmonic.modes;
    }
    harmonic.diagonalize(atoms);
    chosen = std::clamp(chosen, 0, int(harmonic.modes.size()) - 1);
}
void Workshop::changeIsotope(bool all) {
    if (busy())
        stop();
    Geometry g = *this;
    bool resume = oscillate;
    if (all) {
        bool replaceH = std::any_of(atoms.begin(), atoms.end(), [](auto &a) { return a.type == 0; });
        for (auto &a : g.atoms)
            if (a.z() == 1)
                a.type = replaceH ? 1 : 0;
    } else if (active()) {
        auto &a = g.atoms[selected];
        if (a.z() == 1)
            a.type = 1 - a.type;
        else if (a.z() != 9)
            a.type += a.type >= 6 ? -4 : 4;
    }
    if (atoms == g.atoms) {
        tell("Подходящий изотоп не найден");
        return;
    }
    if (apply(g) && spectrumReady())
        oscillate = resume;
}
void Workshop::choose(int index) {
    if (!spectrumReady())
        return;
    chosen = std::clamp(index, 0, int(harmonic.modes.size()) - 1);
    phase = 0;
    oscillate = harmonic.modes[chosen].frequency > 0;
}
V Workshop::displacement(int i) const {
    auto &m = harmonic.modes.at(chosen);
    return m.displacement.at(i) / std::max(1.e-12, m.peak());
}
V Workshop::position(int i) const {
    if (tab == 2 && spectrumReady())
        return atoms[i].r + displacement(i) * (amplitude * std::sin(phase));
    return atoms[i].r;
}
void Workshop::animate() {
    if (tab != 2 || !oscillate || !spectrumReady())
        return;
    double period = harmonic.modes[chosen].period();
    if (period <= 0) {
        oscillate = false;
        return;
    }
    phase = std::fmod(phase + 2. * std::numbers::pi * .32 / period, 2. * std::numbers::pi);
}
void Workshop::escapeSaddle(double sign) {
    if (!spectrumReady() || harmonic.modes[chosen].frequency >= 0)
        return;
    Geometry g = *this;
    double start = surface.energy;
    for (int i = 0; i < count(); i++) {
        g.atoms[i].r = g.atoms[i].r + displacement(i) * (.14 * sign);
        g.atoms[i].v = {};
    }
    if (waterKind(atoms) < 0 && name == "Линейная вода")
        g.name = "Вода";
    if (name == "Плоский аммиак")
        g.name = "Аммиак";
    if (apply(g)) {
        resetLog(true);
        graph = true;
        motion = Relaxing;
        afterRelax = true;
        saddleEnergy = start;
    }
}
void Workshop::excite() {
    if (!spectrumReady())
        return;
    const auto &m = harmonic.modes.at(chosen);
    if (m.frequency <= 0) {
        tell("У мнимой частоты нет периода");
        return;
    }
    Geometry g = *this;
    // Mass-normalized eigenvector. Start at the equilibrium geometry with
    // exactly 0.05 eV of kinetic energy in this normal coordinate.
    for (int i = 0; i < count(); ++i)
        g.atoms[i].v = m.displacement[i] * std::sqrt(2. * .05 / amu);
    if (apply(g)) {
        tab = 0;
        forces = true;
        play();
        tell("Энергия возбуждения   ·   0,050 эВ");
    }
}
} // namespace chem

namespace chem {
void Workshop::replay() {
    if (motion == Replay) {
        stop();
        return;
    }
    stop();
    if (log.size() < 2) {
        tell("Сначала запусти динамику");
        return;
    }
    if (current + 1 == int(log.size()))
        seek(0);
    graph = true;
    motion = Replay;
}
void Workshop::swapBranch() {
    if (alternative.empty()) {
        tell("Вернись к прошлому кадру и запусти расчёт заново");
        return;
    }
    stop();
    int index = std::min(current, int(alternative.size()) - 1);
    try {
        auto r = evaluate(alternative[index].atoms, model);
        if (std::abs(r.energy - alternative[index].u) > 1e-5)
            throw std::runtime_error("Энергия второго запуска не совпала");
        log.swap(alternative);
        current = index;
        auto &f = log[index];
        atoms = f.atoms;
        stepSize = f.dt;
        friction = f.gamma;
        surface = std::move(r);
        graph = true;
        harmonic = {};
        lightModes.clear();
    } catch (const std::exception &e) {
        tell(QString::fromUtf8(e.what()));
    }
}
} // namespace chem

namespace chem {
void Workshop::demoBranch() {
    model = 2;
    stepSize = .1;
    friction = 0;
    load(1);
    tab = 0;
    forces = false;
    labels = false;
    relax();
    while (busy())
        advance();
    warm(600);
    for (int i = 0; i < 600; ++i)
        advance();
    seek(120);
    friction = .025;
    for (int i = 0; i < 480; ++i)
        advance();
    seek(454);
    lens.yaw = .35;
    lens.pitch = -.32;
    name = "Вода";
    selected = 0;
}
} // namespace chem
