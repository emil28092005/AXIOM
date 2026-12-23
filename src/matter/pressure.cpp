#include "window.hpp"
#include "style.hpp"
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QSaveFile>
#include <QTextStream>
#include <QProcess>
#include <QCoreApplication>
#include <QStandardPaths>
#include <cmath>

namespace matter {
Window::Medium Window::medium() const {
    // Match isotherm.py. Drop the first 400 sweeps after the last change
    // of ensemble. Keep the final 100 equal batches of ten, including the
    // variance within each batch. No extrapolation from a single frame.
    Medium result;
    if (solid.trace.empty() || solid.current + 1 != int(solid.trace.size()))
        return result;
    const auto &last = solid.trace.back();
    if (last.state.temperature != 4.2 || last.state.beads != 256 || last.target <= 0.)
        return result;
    result.pressure = last.target;
    double mean = 0, sum = 0;
    for (auto it = solid.trace.rbegin(); it != solid.trace.rend() && result.available < 140; ++it) {
        if (it->state.temperature != 4.2 || it->state.beads != 256 || it->target != result.pressure ||
            it->volume.mean_volume_A3 <= 0 || it->at != last.at - 10 * result.available)
            break;
        ++result.available;
        if (result.available > 100)
            continue;
        const double x = it->volume.mean_volume_A3, d = x - mean;
        mean += d / result.available;
        sum += it->volume.variance_volume_A6 + d * (x - mean);
        result.limited += it->volume.limited;
    }
    if (result.available == 140 && sum > 0 && result.limited == 0) {
        result.molar = mean * .602214076 / double(AX_MOLECULES);
        result.bulk = 13.80649 * 4.2 * mean * 100. / sum;
        result.speed = std::sqrt(result.bulk * 1.e6 * result.molar / (2. * 1000. * 1.00782503223));
    }
    return result;
}
void Window::saveMedium(const QString &path) const {
    const auto m = medium();
    if (m.speed <= 0)
        throw std::runtime_error("Недостаточно данных при постоянном давлении");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        throw std::runtime_error(file.errorString().toStdString());
    QTextStream out(&file);
    out.setLocale(QLocale::c());
    out.setRealNumberPrecision(16);
    out << "pressure_target_MPa,beads,runs,molar_cm3,bulk_modulus_MPa,temperature_K,measured_sweeps\n"
        << m.pressure << ",256,1," << m.molar << ',' << m.bulk << ",4.2,1000\n";
    out.flush();
    if (out.status() != QTextStream::Ok || !file.commit())
        throw std::runtime_error("Ошибка записи AXV");
}
void Window::exportMedium() {
    if (solid.running)
        switchSolid();
    if (medium().speed <= 0) {
        alert("Запустите охлаждение при 1 атм [P] и дождитесь конца расчёта");
        return;
    }
    auto path = QFileDialog::getSaveFileName(
        this, "Сохранить параметры среды для «Эха»",
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/AXIOM-H2.axv",
        "AXIOM (*.axv)");
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += ".axv";
    saveMedium(path);
    auto script = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../ports/godot/play.sh");
    if (!QFileInfo(script).isExecutable() ||
        !QProcess::startDetached(script, {"--echo", QFileInfo(path).absoluteFilePath()}))
        throw std::runtime_error("Параметры записаны. Проверьте наличие ports/godot/play.sh.");
}
void Window::startPressure() {
    auto root = QFileInfo(Session::sample("hydrogen")).dir();
    open(root.filePath("crystal64.axq"));
    applyPressure(.101325, true);
}
void Window::applyPressure(double target, bool ramp) {
    auto &b = solid;
    if (b.current + 1 != int(b.trace.size())) {
        alert("Вернитесь к последней выборке [End]");
        return;
    }
    if (ramp && b.trace.back().state.beads == 1) {
        alert("Для охлаждения нужен образец с квантовыми путями", true);
        return;
    }
    if (b.running)
        switchSolid();
    journey = 0;
    b.scheduled = false;
    b.growth = {};
    b.pressure = target;
    b.volumePlot = true;
    b.ramp = ramp ? b.total : -1;
    b.goal = b.total + (ramp ? 2000 : 500);
    b.running = true;
    update();
}
void Window::pressureMenu(QPoint position) {
    pop(position,
        {"1 атм   /   Охладить до 4,2 K     P", "-", "Закрепить текущий объём", "1 атм   /   0,101325 МПа",
         "10 МПа", "30 МПа", "50 МПа"},
        [this](int i) {
            if (i == 0)
                applyPressure(.101325, true);
            else
                applyPressure(std::array<double, 5>{-1, .101325, 10., 30., 50.}.at(i - 2));
        });
}
void Window::drawVolume(QRect plot) {
    auto &b = solid;
    auto &data = b.trace;
    int x = plot.left(), y = plot.top(), w = plot.width(), h = plot.height();
    auto px = [&](int t) { return x + w * t / b.goal; };
    double low = 1e6, high = 0;
    for (const auto &frame : data) {
        low = std::min(low, frame.molar());
        high = std::max(high, frame.molar());
    }
    low = std::floor(low - .25);
    high = std::max(low + 2., std::ceil(high + .25));
    auto py = [&](double v) { return y + h - qRound((v - low) * h / (high - low)); };
    for (double v : {low, .5 * (low + high), high}) {
        rule(x, py(v), x + w, py(v), border);
        right(x - 12, py(v), fmt(v, 1), 12, dim, 480, 45);
    }
    QPainterPath raw, mean;
    std::vector<double> rolling;
    int stage = 0, window = 0;
    for (int i = 0; i < int(data.size()); ++i) {
        const auto &f = data[i];
        if (i > 0 &&
            (f.target != data[i - 1].target || f.state.temperature != data[i - 1].state.temperature ||
             f.state.beads != data[i - 1].state.beads))
            stage = i;
        double sum = 0;
        int n = std::min(i - stage + 1, 20);
        if (i == b.current)
            window = n;
        for (int j = 0; j < n; ++j)
            sum += data[i - j].molar();
        rolling.push_back(sum / n);
        auto u = px(f.at);
        if (!i)
            raw.moveTo(u, py(f.molar()));
        else
            raw.lineTo(u, py(f.molar()));
        if (i == stage)
            mean.moveTo(u, py(sum / n));
        else
            mean.lineTo(u, py(sum / n));
        if (i == int(data.size()) - 1 || data[i + 1].target != f.target ||
            data[i + 1].state.temperature != f.state.temperature ||
            data[i + 1].state.beads != f.state.beads) {
            int l = px(data[std::max(0, stage - 1)].at);
            if (l > x)
                rule(l, y, l, y + h, soft);
            if (u - l > 38) {
                auto name =
                    fmt(f.state.temperature, f.state.temperature == std::round(f.state.temperature) ? 0 : 1) +
                    " K";
                if (f.target >= 0 && u - l > 145)
                    name += f.target == .101325 ? "  ·  1 атм" : "  ·  " + fmt(f.target, 0) + " МПа";
                text({l, y + h + 1, u - l, 24}, name, 12, f.target >= 0 ? accent : dim, 500, Qt::AlignCenter);
            }
        }
    }
    p->strokePath(raw, QPen(opacity(blue, 165), 1.25));
    p->strokePath(mean, QPen(accent, 2));
    const auto &chosen = data[b.current];
    auto u = px(chosen.at);
    rule(u, y, u, y + h, opacity(ink, 185), 1.3);
    dot(u, py(chosen.molar()), 3.5, blue);
    dot(u, py(rolling[b.current]), 4, accent);
    right(x + w, y - 21, fmt(rolling[b.current], 3) + " см³/моль", 14, accent, 630, 167);
    right(x + w - 165, y - 21, "Среднее за " + QString::number(window) + " отсч.", 13, dim, 500, 172);
    hit({x + w - 320, y - 34, 320, 26}, {},
        "Синий график даёт объём за 10 проходов, бирюзовый — скользящее среднее до 20 точек при одних "
        "условиях.");
}
int Window::pressureDemo(const QString &path) {
    resize(1400, 890);
    startPressure();
    solid.yaw = 9;
    solid.pitch = 8;
    auto saveFrame = [&](QString name) {
        notice.clear();
        mouse = {-100, -100};
        solid.dirty = true;
        saveScreenshot(path + "/" + name + ".png");
        if (!fatal.isEmpty())
            throw std::runtime_error(fatal.toStdString());
    };
    saveFrame("00-start");
    for (int stage : {200, 600, 2000}) {
        while (solid.total < stage) {
            stepSolid();
            finishSolid();
        }
        saveFrame(QString::number(stage));
    }
    saveMedium(path + "/medium.axv");
    if (std::abs(medium().speed - 1495.0463) > .02)
        throw std::runtime_error("Unexpected sample bulk modulus");
    saveSolid(path + "/volume.csv");
    saveQuantum(path + "/expanded.axq");
    resize(1060, 730);
    saveFrame("small");
    const auto &end = solid.trace.back();
    if (end.state.temperature != 4.2 || end.state.beads != 256 || end.target != .101325 ||
        end.state.q6 < .35 || end.molar() < 20 || end.molar() > 26)
        throw std::runtime_error("Pressure test outside range");
    return 0;
}
} // namespace matter
