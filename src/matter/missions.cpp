#include "session.hpp"
#include <algorithm>
namespace matter {
double Mission::duration(int index) {
    return std::array<double, 5>{50, 4000, 2000, 1000, 4000}.at(index);
}
QString Mission::title(int id) {
    return QStringList{"Четыре молекулы", "Из газа в каплю", "Растопить лёд", "Стекло из расплава",
                       "Вырастить кристалл"}
        .at(id);
}
void Mission::begin(int id, Session &sim) {
    switch (id) {
    case 0: {
        ax_config c{};
        check(ax_defaults(AX_HYDROGEN, AX_CLOUD, 8, &c));
        c.box *= .88;
        c.temperature = 410;
        sim.start(c, title(id));
        sim.bath(300, 7);
        break;
    }
    case 1: {
        ax_config c{};
        check(ax_defaults(AX_ARGON, AX_CLOUD, 216, &c));
        c.seed = 67;
        c.temperature = 220;
        sim.start(c, title(id));
        sim.bath(220, 600);
        break;
    }
    case 2:
        sim.openSample("ice", true);
        sim.bath(170, 250);
        break;
    case 3:
        sim.openSample("silicon", true);
        sim.bath(300, 125);
        break;
    case 4: {
        sim.openSample("argon");
        sim.seek(26);
        auto b = sim.at().bytes;
        sim.import(b, title(id));
        sim.bath(65, 400);
        break;
    }
    default:
        throw std::runtime_error("Неизвестная задача");
    }
    sim.film.name = title(id);
    *this = {};
    index = id;
}
QString Mission::text() const {
    switch (index) {
    case 0:
        return "Соберите 4 пары H₂. Отключите термостат и сохраните пары на 50 фс.";
    case 1:
        return "Соберите 65 % атомов в одно плотное скопление на 4 пс. Упорядоченных должно быть меньше 15 "
               "%.";
    case 2:
        return "Снизьте долю упорядоченных частиц до 10 %. Сохраните 80 % в одной капле на 2 пс.";
    case 3:
        return phase == 0
                   ? "Нагрейте кристалл выше 2 300 K. Добейтесь, чтобы порядок сохранили менее 10 % атомов."
                   : "Быстро охладите до 520 K или ниже. Сохраните плотную неупорядоченную структуру на 1 "
                     "пс.";
    case 4:
        return "Добейтесь локального порядка у 45 % атомов. Удержите его 4 пс, сохранив плотную каплю.";
    }
    return {};
}
QString Mission::suggestion() const {
    switch (index) {
    case 0:
        return "Дайте парам остыть при 300 K. Когда все 4 устойчивы, нажмите «Термостат».";
    case 1:
        return "Установите 65 K. Дайте каплям достаточно времени для слияния.";
    case 2:
        return "Попробуйте 365 K. При слишком сильном нагреве часть воды испарится.";
    case 3:
        return phase ? "Снизьте цель до 300 K, пока расплав не успел упорядочиться."
                     : "Попробуйте 3 000 K. Следите за числом упорядоченных атомов.";
    case 4:
        return "Перед пуском задайте 34 K. На максимальной скорости дайте образцу несколько сотен пс.";
    }
    return {};
}
void Mission::observe(const Snapshot &data) {
    if (!active() || !data.s.count)
        return;
    const auto &s = data.s;
    double order = double(s.ordered) / s.count, cluster = double(s.largest) / s.count;
    bool ok = false;
    switch (index) {
    case 0:
        ok = s.count == 8 && s.domains == 4 && data.c.tau == 0;
        break;
    case 1:
        ok = cluster >= .65 && order < .15;
        break;
    case 2:
        ok = cluster >= .8 && order <= .10;
        break;
    case 3:
        if (!phase && s.temperature > 2300 && order < .1)
            phase = 1;
        ok = phase && s.temperature <= 520 && order < .1 && cluster >= .9;
        break;
    case 4:
        ok = order >= .45 && cluster >= .85;
        break;
    }
    if (!ok) {
        since = -1;
        hold = 0;
        return;
    }
    if (since < 0)
        since = s.time;
    hold = s.time - since;
    if (hold + 1.e-6 >= duration(index))
        won = true;
}
double Mission::progress(const Snapshot &data) const {
    if (won)
        return 1;
    if (!active() || !data.s.count)
        return 0;
    auto &s = data.s;
    double order = double(s.ordered) / s.count, cluster = double(s.largest) / s.count;
    double q = 0;
    switch (index) {
    case 0:
        q = s.domains / 4.;
        break;
    case 1:
        q = std::min(cluster / .65, (1 - order) / .85);
        break;
    case 2:
        q = std::min(cluster / .8, (1 - order) / .9);
        break;
    case 3:
        q = phase ? .5 + .5 * std::clamp((2300 - s.temperature) / 1780., 0., 1.)
                  : .5 * std::min(s.temperature / 2300, (1 - order) / .9);
        break;
    case 4:
        q = std::min(order / .45, cluster / .85);
        break;
    }
    return .72 * std::clamp(q, 0., 1.) + .28 * std::clamp(hold / duration(index), 0., 1.);
}
} // namespace matter
