#include "workshop.h"
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

namespace chem {
namespace {
[[noreturn]] void fail(const char *why = "Повреждённый файл опыта") {
    throw std::runtime_error(why);
}
int species(QString name) {
    for (int i = 0; i < int(std::size(elements)); ++i)
        if (name == elements[i].symbol)
            return i;
    if (name == "2H")
        return 1;
    fail("Допустимы H, D, C, N, O, F, 13C, 15N и 18O");
}
double real(const QJsonValue &v, double lo = -1.e8, double hi = 1.e8) {
    if (!v.isDouble() || !(v.toDouble() >= lo && v.toDouble() <= hi))
        fail();
    return v.toDouble();
}
int integer(const QJsonValue &v, int lo, int hi) {
    double n = real(v, lo, hi);
    if (std::floor(n) != n)
        fail();
    return int(n);
}
template <class F> void writeText(const QString &file, F write) {
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly))
        fail("Не удалось открыть файл для записи");
    QTextStream text(&out);
    text.setLocale(QLocale::c());
    text.setRealNumberPrecision(17);
    write(text);
    text.flush();
    if (text.status() != QTextStream::Ok || !out.commit())
        fail("Не удалось сохранить файл");
}
QJsonArray encode(const std::deque<Frame> &frames) {
    QJsonArray data;
    for (auto &f : frames) {
        QJsonArray row{f.time, f.u, f.k, f.force, f.dipole, f.dt, f.gamma};
        for (auto &a : f.atoms) {
            for (double p : a.r.data)
                row.append(p);
            for (double p : a.v.data)
                row.append(p);
        }
        data.append(row);
    }
    return data;
}
std::deque<Frame> decode(const QJsonValue &v, const Atoms &base, bool minimization) {
    if (!v.isArray() || v.toArray().size() > Workshop::historyLimit)
        fail();
    std::deque<Frame> output;
    auto records = v.toArray();
    for (const auto &record : records) {
        auto row = record.toArray();
        if (row.size() != int(base.size() * 6 + 7))
            fail();
        Frame f{base,
                real(row.at(0), 0),
                real(row.at(1)),
                real(row.at(2), 0),
                real(row.at(3), 0),
                real(row.at(4), 0),
                real(row.at(5), 1e-5, .5),
                real(row.at(6), 0, .5)};
        if (minimization) {
            if (f.time != 0 || f.k > 1e-10 || (!output.empty() && f.u > output.back().u + 1.e-10))
                fail();
        } else if (!output.empty() && std::abs(f.time - output.back().time - f.dt) > 1.e-7)
            fail();
        int index = 7;
        for (auto &atom : f.atoms) {
            for (auto &p : atom.r.data)
                p = real(row.at(index++));
            for (auto &p : atom.v.data)
                p = real(row.at(index++));
            if (atom.fixed && atom.v.norm() != 0)
                fail();
        }
        validate(f.atoms);
        if (std::abs(kinetic(f.atoms) - f.k) > 1.e-8)
            fail();
        output.push_back(std::move(f));
    }
    return output;
}
} // namespace
void Workshop::saveStudy(const QString &file) const {
    QJsonArray types;
    for (auto &atom : atoms)
        types.append(QJsonArray{atom.element().symbol, atom.fixed});
    auto t = lens.target;
    QJsonObject root{{"format", "AXIOM/workshop"},
                     {"version", 1},
                     {"name", name},
                     {"gfn", model},
                     {"atoms", types},
                     {"selection", selected},
                     {"optimization", search},
                     {"cursor", current},
                     {"frames", encode(log)},
                     {"alternative", encode(alternative)},
                     {"dt_fs", stepSize},
                     {"gamma_per_fs", friction},
                     {"camera", QJsonArray{lens.yaw, lens.pitch, lens.zoom, lens.span, t[0], t[1], t[2],
                                           lens.pan.x(), lens.pan.y()}},
                     {"view", QJsonObject{{"tab", tab},
                                          {"plot", graph},
                                          {"labels", labels},
                                          {"forces", forces},
                                          {"orbital", moView},
                                          {"mo_offset", moOffset},
                                          {"density_iso", densityIso},
                                          {"mo_iso", amplitudeIso},
                                          {"slice", section},
                                          {"depth", cut},
                                          {"nuclei", showNuclei},
                                          {"mode", spectrumReady() ? chosen : -1},
                                          {"arrows", arrows}}}};
    QSaveFile out(file);
    auto data = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit())
        fail("Не удалось сохранить опыт");
}
void Workshop::openStudy(const QString &file) {
    if (QFileInfo(file).suffix().compare("xyz", Qt::CaseInsensitive) == 0) {
        importXYZ(file);
        return;
    }
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly))
        fail("Не удалось прочитать опыт");
    if (in.size() > 64 * 1024 * 1024)
        fail("Файл больше 64 МБ");
    auto obj = QJsonDocument::fromJson(in.readAll()).object();
    if (obj["format"].toString() != "AXIOM/workshop" || obj["version"].toInt() != 1)
        fail("Неизвестный формат опыта AXIOM");
    int level = integer(obj["gfn"], 1, 2);
    auto title = obj["name"].toString().simplified().left(42);
    if (!obj["atoms"].isArray() || !obj["optimization"].isBool())
        fail();
    auto types = obj["atoms"].toArray();
    if (types.size() > capacity)
        fail();
    Atoms base;
    for (auto type : types) {
        auto row = type.toArray();
        if (row.size() != 2 || !row.at(1).isBool())
            fail();
        base.push_back({species(row.at(0).toString()), {}, {}, row.at(1).toBool()});
    }
    int focus = integer(obj["selection"], -1, int(base.size()) - 1);
    bool minimizing = obj["optimization"].toBool();
    auto timeline = decode(obj["frames"], base, minimizing);
    auto old = decode(obj["alternative"], base, false);
    if (timeline.empty() || (minimizing && !old.empty()))
        fail();
    int index = integer(obj["cursor"], 0, int(timeline.size()) - 1);
    double dt = real(obj["dt_fs"], 1.e-5, .5), gamma = real(obj["gamma_per_fs"], 0, .5);
    auto cam = obj["camera"].toArray();
    if (cam.size() != 9)
        fail();
    Lens camera;
    camera.yaw = real(cam.at(0));
    camera.pitch = real(cam.at(1));
    camera.zoom = real(cam.at(2), .1, 7);
    camera.span = real(cam.at(3), .1, 1000);
    for (int i = 0; i < 3; ++i)
        camera.target[i] = real(cam.at(4 + i), -500, 500);
    camera.pan = {real(cam.at(7), -1.e6, 1.e6), real(cam.at(8), -1.e6, 1.e6)};
    auto settings = obj["view"].toObject();
    int mode = integer(settings["mode"], -1, 3 * capacity);
    int page = integer(settings["tab"], 0, 2);
    auto offset = integer(settings["mo_offset"], -128, 128);
    double den = real(settings["density_iso"], 1.e-4, .2), mo = real(settings["mo_iso"], .001, .5);
    double depth = real(settings["depth"], -500, 500);
    const auto &f = timeline[index];
    auto check = evaluate(f.atoms, level);
    if (std::abs(check.energy - f.u) > 1.e-5 || std::abs(check.dipole.norm() - f.dipole) > 1.e-4 ||
        std::abs(check.maxForce(f.atoms) - f.force) > 1.e-4)
        fail("Сохранённая точка не соответствует расчёту");
    // Replace the active experiment only after the entire file was parsed.
    saveUndo();
    stop();
    optimizer.clear();
    static_cast<Geometry &>(*this) = {f.atoms, focus, title, level};
    surface = std::move(check);
    log = std::move(timeline);
    alternative = std::move(old);
    saddleEnergy.reset();
    current = index;
    search = minimizing;
    stepSize = dt;
    friction = gamma;
    lens = camera;
    tool = atoms.empty() ? Add : Move;
    turning = false;
    measure.clear();
    tab = page;
    graph = settings["plot"].toBool();
    labels = settings["labels"].toBool();
    forces = settings["forces"].toBool();
    moView = settings["orbital"].toBool();
    moOffset = offset;
    densityIso = den;
    amplitudeIso = mo;
    section = settings["slice"].toBool();
    cut = depth;
    showNuclei = settings["nuclei"].toBool();
    arrows = settings["arrows"].toBool();
    harmonic = {};
    lightModes.clear();
    chosen = 0;
    phase = 0;
    pendingChoice = -1;
    if (page == 2 && mode >= 0 && surface.maxForce(atoms) < Minimizer::tolerance) {
        pendingChoice = mode;
        vibrate();
    }
    tell("Опыт открыт   ·   " + QString::number(log.size()) + " кадров");
}
void Workshop::importXYZ(const QString &file) {
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly))
        fail("Не удалось открыть XYZ");
    auto line = [&]() {
        auto row = in.readLine(4097);
        if (row.size() >= 4096)
            fail("Слишком длинная строка XYZ");
        return QString::fromUtf8(row).simplified();
    };
    bool ok = false;
    int count = line().toInt(&ok);
    if (!ok || count < 1 || count > capacity)
        fail("Формат XYZ рассчитан на 1–32 атома");
    line(); // standard comment line
    Atoms a;
    for (int i = 0; i < count; ++i) {
        auto row = line().split(' ');
        if (row.size() < 4)
            fail("Неполная строка XYZ");
        Atom node{species(row[0])};
        for (int j = 0; j < 3; ++j) {
            node.r[j] = row[1 + j].toDouble(&ok);
            if (!ok)
                fail("Ошибка координат XYZ");
        }
        a.push_back(node);
    }
    validate(a);
    if (apply({a, 0, QFileInfo(file).completeBaseName().simplified().left(28), model})) {
        tab = 0;
        graph = false;
        tool = Move;
        turning = false;
        lens.fit(atoms);
        tell(in.atEnd() ? "Геометрия загружена" : "Из XYZ загружен первый кадр");
    } else
        throw std::runtime_error(message.toStdString());
}
void Workshop::exportXYZ(const QString &file, bool whole) const {
    if (atoms.empty())
        fail("Сначала добавь атомы");
    writeText(file, [&](QTextStream &out) {
        for (int i = 0; i < int(log.size()); ++i) {
            if (!whole && i != current)
                continue;
            auto &f = log[i];
            out << count() << "\nAXIOM GFN" << model << "-xTB " << (search ? "iteration=" : "time_fs=");
            if (search)
                out << i;
            else
                out << f.time;
            out << " U_eV=" << f.u << " K_eV=" << f.k << " positions_angstrom\n";
            for (auto &a : f.atoms)
                out << a.element().symbol << ' ' << a.r[0] << ' ' << a.r[1] << ' ' << a.r[2] << '\n';
        }
    });
}
void Workshop::exportCSV(const QString &file, bool modes) const {
    if (modes && !spectrumReady())
        fail("Сначала рассчитай спектр");
    writeText(file, [&](QTextStream &out) {
        if (modes) {
            out << "mode,frequency_cm-1,period_fs,dipole_derivative_squared_D2_per_A2_u,NIST_gas_cm-1";
            for (int i = 0; i < count(); ++i)
                for (char axis : {'x', 'y', 'z'})
                    out << ',' << atoms[i].element().symbol << i + 1 << '_' << axis;
            out << '\n';
            int index = 0;
            for (auto &m : harmonic.modes) {
                out << ++index << ',' << m.frequency << ',';
                if (m.frequency > 0)
                    out << m.period();
                out << ',' << m.intensity << ',';
                double value = waterReference(waterKind(atoms), waterMode(atoms, m));
                if (value)
                    out << value;
                for (auto &v : m.displacement)
                    for (double q : v.data)
                        out << ',' << q;
                out << '\n';
            }
        } else {
            out << "branch,frame,optimization,time_fs,U_eV,K_eV,E_eV,max_force_eV_A,dipole_D,dt_fs,gamma_"
                   "per_fs,T_kin_K\n";
            auto series = [&](const auto &records, int branch) {
                int i = 0;
                for (auto &f : records) {
                    out << branch << ',' << i++ << ',' << int(search) << ',' << f.time << ',' << f.u << ','
                        << f.k << ',' << f.total() << ',' << f.force << ',' << f.dipole << ',' << f.dt
                        << ',' << f.gamma << ',';
                    if (auto n = degrees(f.atoms); n && !search)
                        out << temperatureOf(f.atoms);
                    out << '\n';
                }
            };
            series(log, 0);
            series(alternative, 1);
        }
    });
}
} // namespace chem
