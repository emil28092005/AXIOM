#include "session.hpp"
#include <QFile>
#include <QDir>
#include <QSaveFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTextStream>
#include <QtEndian>
#include <algorithm>
#include <cmath>

namespace matter {
namespace {
constexpr char tag[] = "AXR1\r\n\x1a\n";
constexpr int maximumSize = 64 * 1024 * 1024;
void ensure(bool ok, const QString &error = "Неверный формат записи") {
    if (!ok)
        throw std::runtime_error(error.toStdString());
}
void writeBlock(QSaveFile &file, const QByteArray &data) {
    uint32_t size = qToLittleEndian(uint32_t(data.size()));
    ensure(file.write(reinterpret_cast<const char *>(&size), 4) == 4 && file.write(data) == data.size(),
           file.errorString());
}
QByteArray readBlock(QFile &f, int max) {
    uint32_t v = 0;
    ensure(f.read(reinterpret_cast<char *>(&v), 4) == 4);
    auto n = qFromLittleEndian(v);
    ensure(n > 0 && n <= uint32_t(max) && n <= f.bytesAvailable());
    auto data = f.read(n);
    ensure(data.size() == n);
    return data;
}
Update run(ax_world *w, uint32_t n) {
    QElapsedTimer t;
    t.start();
    check(ax_step(w, n));
    Update u;
    u.steps = n;
    u.milliseconds = t.nsecsElapsed() * 1.e-6;
    u.data.read(w);
    u.bytes = save(w);
    return u;
}
Moment point(ax_world *w, QByteArray bytes) {
    ax_stats s;
    ax_config c;
    check(ax_configuration(w, &c));
    check(ax_observe(w, &s));
    return {std::move(bytes), s, c.temperature, c.tau};
}
} // namespace
QString Session::sample(QString slug) {
    QDir root(QCoreApplication::applicationDirPath());
    QString path = "sample/matter/" + slug + ".axr";
    if (QFile::exists(root.filePath(path)))
        return root.filePath(path);
    return root.filePath("../" + path);
}
Session::Session() : state(empty()) {
    now.read(state.get());
    append(save(state.get()));
}
Session::~Session() {
    if (busy())
        pending.wait();
}
bool Session::ready() const {
    return busy() && pending.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready;
}
void Session::append(QByteArray b) {
    auto &list = film.history;
    if (!list.empty() && list.back().bytes == b)
        return;
    list.push_back({std::move(b), now.s, now.c.temperature, now.c.tau});
    auto memory = [&]() {
        qsizetype sum = 0;
        for (auto &p : list)
            sum += p.bytes.size();
        return sum;
    };
    // Keep the starting point and the recent half at full resolution.
    while ((list.size() > 1040 || memory() > memoryBudget) && list.size() > 4) {
        size_t mid = list.size() / 2;
        std::vector<Moment> kept;
        kept.reserve(list.size() - mid / 2);
        for (size_t i = 0; i < list.size(); i++)
            if (i >= mid || !(i & 1))
                kept.push_back(std::move(list[i]));
        list = std::move(kept);
    }
    film.index = size() - 1;
}
void Session::fork() {
    if (film.index + 1 < size()) {
        previous = film;
        film.history.resize(film.index + 1);
    }
}
void Session::accept(Update update) {
    if (update.steps) {
        double cost = update.milliseconds / update.steps;
        msPerStep = std::clamp(.65 * msPerStep + .35 * cost, .001, 80.);
    }
    fork();
    now = std::move(update.data);
    append(std::move(update.bytes));
}
void Session::request(uint32_t n) {
    ensure(!busy(), "Уже идёт расчёт");
    if (!n)
        return;
    pending = std::async(std::launch::async, run, state.get(), n);
}
void Session::finish() {
    if (busy())
        accept(pending.get());
}
void Session::step(uint32_t n) {
    finish();
    accept(run(state.get(), n));
}
void Session::replace(Track other, Handle w) {
    finish();
    Snapshot output;
    output.read(w.get());
    if (film.history.size() > 1 || now.s.count)
        previous = std::move(film);
    state = std::move(w);
    film = std::move(other);
    now = std::move(output);
    msPerStep = now.c.material == AX_HYDROGEN ? .05 : std::max(.08, now.s.count * .0013);
}
void Session::start(ax_config c, QString title) {
    auto w = make(c);
    Track t;
    t.name = title;
    t.history.push_back(point(w.get(), save(w.get())));
    replace(std::move(t), std::move(w));
}
void Session::import(const QByteArray &save, QString title) {
    auto w = empty();
    restore(w.get(), save);
    Track t;
    t.name = title;
    t.history.push_back(point(w.get(), save));
    replace(std::move(t), std::move(w));
}
void Session::seek(int index) {
    finish();
    index = std::clamp(index, 0, size() - 1);
    if (index == film.index)
        return;
    restore(state.get(), film.history[index].bytes);
    film.index = index;
    now.read(state.get());
}
void Session::swap() {
    finish();
    if (!previous)
        return;
    auto w = empty();
    restore(w.get(), previous->history.at(previous->index).bytes);
    std::swap(film, *previous);
    state = std::move(w);
    now.read(state.get());
}
void Session::bath(double target, double tau) {
    finish();
    check(ax_bath(state.get(), target, tau));
    if (now.c.temperature == target && now.c.tau == tau)
        return;
    fork();
    now.read(state.get());
    append(save(state.get()));
}
void Session::box(double size, uint32_t boundary, bool scale) {
    finish();
    check(ax_box(state.get(), size, boundary, scale));
    fork();
    now.read(state.get());
    append(save(state.get()));
}
unsigned Session::apply(ax_brush b) {
    finish();
    uint32_t n;
    check(ax_apply(state.get(), &b, &n));
    if (n) {
        fork();
        now.read(state.get());
        append(save(state.get()));
    }
    return n;
}
void Session::updateSites(const std::vector<ax_body> &bodies) {
    finish();
    check(ax_update(state.get(), bodies.data(), uint32_t(bodies.size())));
    fork();
    now.read(state.get());
    append(save(state.get()));
}
void Session::openSample(QString slug, bool single) {
    load(sample(slug), single);
}
void Session::load(const QString &path, bool single) {
    QFile file(path);
    ensure(file.open(QIODevice::ReadOnly), file.errorString());
    ensure(file.size() <= maximumSize && file.size() > 0, "Неверный размер файла");
    if (file.peek(8) == QByteArray("AXMB0001", 8)) {
        import(file.readAll(), QFileInfo(path).completeBaseName());
        return;
    }
    ensure(file.read(8) == QByteArray(tag, 8));
    auto meta = QJsonDocument::fromJson(readBlock(file, 16384));
    ensure(meta.isObject());
    auto obj = meta.object();
    Track t;
    t.index = obj["cursor"].toInt(-1);
    t.name = obj["name"].toString().left(64).simplified();
    if (t.name.isEmpty())
        t.name = QFileInfo(path).completeBaseName();
    t.view = obj["view"].toObject();
    auto w = empty();
    int material = -1, idx = 0;
    while (!file.atEnd()) {
        ensure(idx < 1200);
        auto b = readBlock(file, 120 + AX_MAX_COUNT * 52);
        if (!single || idx == t.index) {
            restore(w.get(), b);
            ax_config c{};
            check(ax_configuration(w.get(), &c));
            if (material < 0)
                material = int(c.material);
            ensure(material == int(c.material));
            auto p = point(w.get(), std::move(b));
            if (!t.history.empty())
                ensure(p.s.time >= t.history.back().s.time);
            t.history.push_back(std::move(p));
        }
        ++idx;
    }
    ensure(t.index >= 0 && t.index < idx && !t.history.empty());
    if (single)
        t.index = 0;
    restore(w.get(), t.history[t.index].bytes);
    replace(std::move(t), std::move(w));
}
void Session::saveFile(const QString &path, bool history, const QJsonObject &view) const {
    QSaveFile f(path);
    ensure(f.open(QIODevice::WriteOnly), f.errorString());
    if (history) {
        QJsonObject json{{"name", film.name.left(64)}, {"cursor", film.index}, {"view", view}};
        ensure(f.write(tag, 8) == 8, f.errorString());
        writeBlock(f, QJsonDocument(json).toJson(QJsonDocument::Compact));
        for (auto &p : film.history)
            writeBlock(f, p.bytes);
        ensure(f.size() <= maximumSize, "Запись слишком велика");
    } else
        ensure(f.write(at().bytes) == at().bytes.size(), f.errorString());
    ensure(f.commit(), f.errorString());
}
void Session::exportCsv(const QString &path) const {
    QSaveFile f(path);
    ensure(f.open(QIODevice::WriteOnly), f.errorString());
    QTextStream o(&f);
    o.setLocale(QLocale::c());
    o.setRealNumberPrecision(15);
    o << "step,time_fs,count,temperature_K,bath_K,tau_fs,kinetic_eV,potential_eV,bath_eV,work_eV,"
         "pressure_MPa,density_g_cm3,neighbors,dense,ordered,largest,domains,order\n";
    for (auto &frame : film.history) {
        const auto &s = frame.s;
        o << s.steps << ',' << s.time << ',' << s.count << ',' << s.temperature << ',' << frame.target << ','
          << frame.tau << ',' << s.kinetic << ',' << s.potential << ',' << s.heat << ',' << s.work << ','
          << s.pressure_mpa << ',' << s.density_g_cm3 << ',' << s.coordination << ',' << s.dense << ','
          << s.ordered << ',' << s.largest << ',' << s.domains << ',' << s.order << '\n';
    }
    o.flush();
    ensure(f.commit(), f.errorString());
}
void Session::exportXyz(const QString &path, bool all) const {
    QSaveFile f(path);
    ensure(f.open(QIODevice::WriteOnly), f.errorString());
    QTextStream o(&f);
    o.setLocale(QLocale::c());
    o.setRealNumberPrecision(12);
    auto w = empty();
    Snapshot a;
    for (int k = all ? 0 : film.index; k < (all ? size() : film.index + 1); k++) {
        restore(w.get(), film.history[k].bytes);
        a.read(w.get());
        bool water = a.c.material == AX_WATER;
        QString label = QStringList{"Ar", "O", "Si", "H"}[a.c.material];
        if (a.c.material == AX_HYDROGEN && a.c.mass > 1.6)
            label = "D";
        o << a.s.count << "\nProperties=species:S:1:pos:R:3:velocity:R:3:id:I:1 time_fs=" << a.s.time
          << " T_K=" << a.s.temperature << " box_A=" << a.c.box << " mass_u=" << a.c.mass
          << (water ? " coarse_grained=mW" : "") << "\n";
        for (auto &b : a.bodies)
            o << label << ' ' << b.position.x << ' ' << b.position.y << ' ' << b.position.z << ' '
              << b.velocity.x << ' ' << b.velocity.y << ' ' << b.velocity.z << ' ' << b.id << '\n';
    }
    o.flush();
    ensure(f.commit(), f.errorString());
}
} // namespace matter
