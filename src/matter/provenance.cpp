#include "provenance.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

namespace matter {
void recombine(CellSource &cell, uint64_t seed) {
    ax_radiation light{10000, 1.e11, 18, 0};
    check(ax_plasma_begin(&cell.gas, 8, seed));
    while (cell.gas.atoms < 8) {
        ax_transition t{};
        check(ax_plasma_event(&cell.gas, &light, &t));
        cell.photons.at(t.proton - 1) = t;
    }
}
bool recoverSources(const QString &folder, const ax_sample &sample, Sources &out) {
    if (!sample.traced || !sample.electron[0])
        return false;
    QDir root(folder);
    QFile fp(root.filePath("cells.csv"));
    if (!QFileInfo(fp).isFile() || fp.size() > 16384 || !fp.open(QIODevice::ReadOnly))
        return false;
    if (!fp.readLine().startsWith("cell,seed,gas_seed,"))
        return false;
    Sources result{};
    for (int i = 0; i < AX_CELLS; i++) {
        auto columns = fp.readLine().trimmed().split(',');
        if (columns.size() != 8 || columns[0] != QByteArray::number(i))
            return false;
        bool ok = false;
        auto md = columns[1].toULongLong(&ok);
        if (!ok)
            return false;
        auto gas = columns[2].toULongLong(&ok);
        if (!ok)
            return false;
        auto &cell = result[i];
        QFile input(root.filePath(QString::number(i) + ".axm"));
        if (!QFileInfo(input).isFile() || input.size() != 536 || !input.open(QIODevice::ReadOnly))
            return false;
        cell.bytes = input.readAll();
        auto world = empty();
        if (ax_restore(world.get(), cell.bytes.constData(), size_t(cell.bytes.size())) != AX_OK)
            return false;
        ax_config config{};
        check(ax_configuration(world.get(), &config));
        if (config.material != AX_HYDROGEN || config.count != 8 || config.seed != md)
            return false;
        recombine(cell, gas);
        ax_hpair pairs[AX_MAX_H_PAIRS]{};
        uint32_t count = 0;
        check(ax_pairs(world.get(), pairs, AX_MAX_H_PAIRS, &count));
        int j = 8 * i;
        for (uint32_t p = 0; p < count; p++)
            if (pairs[p].bound) {
                for (auto id : {pairs[p].first, pairs[p].second}) {
                    if (id < 1 || id > 8 || j >= 8 * i + 8 || sample.proton[j] != 8 * i + id ||
                        sample.electron[j] != 8 * i + cell.gas.occupant[id - 1])
                        return false;
                    ++j;
                }
            }
        if (j != 8 * i + 8)
            return false;
    }
    out = std::move(result);
    return true;
}
} // namespace matter
