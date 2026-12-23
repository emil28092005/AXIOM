#pragma once
#include <QColor>
#include <QFont>
#include <cmath>
namespace matter {
inline const QColor bg("#0b111c"), panel("#101925"), border("#223246"), ink("#edf4ff"), dim("#9bafc7"),
    soft("#7088a5"), accent("#5de5c9"), gold("#ffc06b"), blue("#80a8ff"), rose("#ff8b79"), active("#183b3c"),
    tile("#182536"), pale("#101f30");
inline QString fmt(double x, int n = 1) {
    if (std::abs(x) < .499999 * std::pow(10., -n))
        x = 0;
    return QString::number(x, 'f', n).replace('.', ',');
}
inline QFont typeface(int px, int weight = 400, bool mono = false) {
    QFont f(mono ? "Noto Sans Mono" : "Noto Sans");
    f.setPixelSize(px);
    f.setWeight(QFont::Weight(weight));
    return f;
}
inline QColor opacity(QColor c, int a) {
    c.setAlpha(a);
    return c;
}
} // namespace matter
