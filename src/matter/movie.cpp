#include "window.hpp"
#include <cstdio>
#include <cmath>
#include <numbers>

namespace matter {
// Plasma events, the equilibrium projector and the challenge run live.
// Other chapters use recorded checkpoints. No prescribed particle paths.
int Window::movie() {
    resize(1280, 800);
    mouse = {-100, -100};
    auto emitFrame = [&] {
        notice.clear();
        refresh();
        auto img = grab().toImage().convertToFormat(QImage::Format_RGBA8888);
        if (!fatal.isEmpty() || img.width() != 1280 || img.height() != 800 || img.bytesPerLine() != 5120)
            throw std::runtime_error("Unable to capture video frame");
        size_t bytes = size_t(img.sizeInBytes());
        if (std::fwrite(img.constBits(), 1, bytes, stdout) != bytes)
            throw std::runtime_error("Video pipe closed");
    };
    auto show = [&](QString scene, QString topic) {
        sample(scene, true);
        chapter = topic;
        sim.previous.reset();
        lens.chamber = false;
    };
    auto smooth = [](double t) {
        t = std::clamp(t, 0., 1.);
        return t * t * (3 - 2 * t);
    };
    auto follow = [&](float amount) {
        Lens goal = lens;
        if (s.dense > s.count * .44)
            goal.fit(now, amount);
        else {
            goal.zoom = .91;
            goal.center = {};
        }
        lens.zoom += .091f * (goal.zoom - lens.zoom);
        lens.center += .091f * (goal.center - lens.center);
    };
    show("argon", "AXIOM    /    МАТЕРИЯ");
    caption = "216 атомов аргона. Это зерно выросло при охлаждении газа.";
    for (int i = 0; i < 90; ++i) {
        lens.yaw = 21 + i * .24f;
        lens.pitch = 15 + i * .06f;
        lens.pan = {0, -.013};
        emitFrame();
    }
    chapter = "01    /    АТОМЫ";
    startOrigin();
    for (int i = 0; i < 270; ++i) {
        if (i >= 30 && i < 230 && (i - 30) % 25 == 0)
            stepOrigin();
        origin.frameElapsed = i < 30 ? 0 : i >= 230 ? 900 : (i - 30) % 25 * 1000 / 30;
        caption = i < 92    ? "В горячем газе восемь свободных протонов и восемь электронов."
                  : i < 206 ? "При захвате электрона образуется атом H и испускается фотон."
                            : "Восемь атомов. Переносим их в маленькую ячейку с охлаждением.";
        emitFrame();
    }
    origin.frameElapsed = -1;
    confine();
    const auto initial = sim.at().bytes;
    show("hydrogen", "02    /    СВЯЗИ");
    sim.seek(0);
    // The sample's first checkpoint precedes the 300 K thermostat switch.
    sim.bath(300, 7);
    if (initial != sim.at().bytes)
        throw std::runtime_error("Mismatched captured H inventory");
    show("hydrogen", "02    /    СВЯЗИ");
    lens.zoom = .91f;
    showTags = false;
    lens.pan = {0, -.01};
    for (int i = 0; i < 390; ++i) {
        int frame = i < 35    ? 0
                    : i < 158 ? qRound((i - 35) * .48)
                    : i < 310 ? qRound(59 + (i - 158) * 3.69)
                              : qRound(620 + (i - 310) * 210. / 79.);
        sim.seek(frame);
        lens.yaw = -32 + i * .142f;
        lens.pitch = 12 + 8 * std::sin(i * .017);
        caption = i < 92    ? "В начале восемь атомов H. Электронная энергия зависит от их положения."
                  : i < 263 ? "При сближении образуются пары. Термостат отводит энергию."
                  : i < 310 ? "Четыре H₂. Справа видны длины связей и синглетный вклад."
                            : "Термостат отключён. Те же четыре пары сохраняются ещё 210 фс.";
        emitFrame();
    }
    startGround();
    if (!ground.visible)
        throw std::runtime_error("No molecular feed for projection");
    chapter = "03    /    КЛАСТЕР";
    for (int i = 0; i < 270; ++i) {
        if (i % 3 == 0 && ground.running) {
            stepGround();
            finishGround();
        }
        ground.points = i >= 164;
        ground.yaw = 21 + i * .25f;
        ground.dirty = true;
        caption = i < 85    ? "Считаем основное состояние четырёх молекул в предположении пара-H₂."
                  : i < 164 ? "Энергия ниже порога распада на четыре молекулы. Видна одна выборка."
                            : "Так распределены центры молекул по многим квантовым выборкам.";
        emitFrame();
    }
    chapter = "04    /    ПАРАВОДОРОД";
    startSolid(true);
    for (int i = 0; i < 480; ++i) {
        if (i == 390) {
            solid.mode = 0;
            solid.select = 1;
            solid.dirty = true;
            chapter = "05    /    ВНУТРИ H₂";
            caption = "Выбираем первую молекулу, собранную в ячейке с восемью ядрами.";
            for (int j = 0; j < 40; ++j)
                emitFrame();
            enterBond(1);
            double distance = solid.bondLength;
            for (int j = 0; j < 170; ++j) {
                solid.sliced = j >= 88;
                solid.difference = j >= 88;
                solid.bondPitch = .14 * std::sin(.037 * j);
                solid.bondYaw = j >= 88 ? 0. : .45 * std::sin(std::numbers::pi * j / 88.);
                changeBondDistance(distance + .11 * std::sin(.045 * j));
                caption = j < 88 ? "Электронная плотность свободной H₂ при разных расстояниях между ядрами."
                                 : "Бирюзовый цвет показывает прирост плотности относительно двух атомов.";
                emitFrame();
            }
            leaveBond();
            solid.select = -1;
            chapter = "05    /    НАГРЕВ";
        }
        if (i < 230 || (i >= 390 && i < 480)) {
            if (i == 390)
                coolSolid(60);
            stepSolid();
            finishSolid();
        }
        solid.yaw = 9 + 11 * std::sin(.015 * i);
        solid.pitch = 7 + 6 * std::sin(.022 * i);
        solid.mode = i < 242 ? 0 : i < 282 ? 1 : i < 339 ? 2 : i < 390 ? 3 : 0;
        if (solid.mode == 3) {
            solid.yaw = 4 + 3 * std::cos(.16 * i);
            solid.pitch = 4;
        }
        solid.dirty = true;
        caption = i < 92    ? "Четыре H₂ и ещё 28 из семи ячеек. Начальные положения случайны."
                  : i < 152 ? "Охлаждение при заданной плотности. По горизонтали — шаги Монте-Карло."
                  : i < 242 ? "В этом запуске возникает гранецентрированная кубическая решётка."
                  : i < 282 ? "Точки показывают квантовое размытие центра каждой молекулы."
                  : i < 339 ? "Яркие пятна дифракции показывают периодичность образца."
                  : i < 390 ? "Та же ячейка повторена по трём осям. Рассчитаны 32 молекулы."
                            : "Нагрев до 60 K разрушает дальний порядок в этой ячейке.";
        emitFrame();
    }
    closeSolid();
    closeGround();
    chapter = "06    /    ДАВЛЕНИЕ";
    startPressure();
    solid.yaw = 10;
    solid.pitch = 9;
    for (int i = 0; i < 270; ++i) {
        if (i >= 30 && i < 230) {
            stepSolid();
            finishSolid();
        }
        solid.yaw = 10.f + 6.f * std::sin(.023 * i);
        solid.pitch = 9.f + 3.f * std::sin(.019 * i);
        solid.dirty = true;
        caption = i < 92    ? "Другой запуск с 64 срезами. Охлаждаем под давлением в одну атмосферу."
                  : i < 182 ? "Объём куба теперь может изменяться. Сетка уточнена до 256 срезов."
                            : "При 4,2 K объём колеблется. Кристаллический порядок сохраняется.";
        emitFrame();
    }
    closeSolid();
    show("argon", "07    /    АРГОН");
    lens.zoom = 1.;
    lens.center = {};
    lens.pan = {0, -.01};
    lens.chamber = true;
    for (int i = 0; i < 450; ++i) {
        int frame = i < 130   ? qRound(std::max(0, i - 18) * 26. / 112.)
                    : i < 322 ? qRound(26 + (i - 130) * 254. / 192.)
                    : i < 366 ? 280
                              : qRound(280 + (i - 366) * 36. / 83.);
        sim.seek(frame);
        lens.yaw = 8 + i * .205f;
        lens.pitch = 12 + 12 * std::sin(i * .014);
        follow(.67f);
        caption = i < 85    ? "Охлаждение. Частицы сближаются под действием взаимного притяжения."
                  : i < 181 ? "Бирюзовым отмечены атомы с плотным окружением."
                  : i < 322 ? "При дальнейшем охлаждении растёт область кристаллического порядка."
                  : i < 367 ? "В зерне 175 атомов из 216 имеют согласованное окружение."
                            : "Нагрев разрушает зерно. Атомы снова заполняют бокс.";
        emitFrame();
    }
    show("water", "08    /    ВОДА");
    lens.zoom = .92f;
    lens.center = {};
    lens.pan = {0, -.02};
    lens.mode = Atoms;
    for (int i = 0; i < 280; ++i) {
        sim.seek(i < 155 ? qRound(i * 38. / 155.) : 38 + qRound((i - 155) * 49. / 124.));
        lens.yaw = 6 + i * .245f;
        lens.pitch = 17 + 4 * std::sin(.03 * i);
        follow(.645f);
        if (i >= 139)
            lens.mode = Surface;
        caption = i < 139 ? "В модели mW каждая частица представляет одну молекулу H₂O."
                          : "Эта поверхность построена по плотности тех же 256 частиц.";
        emitFrame();
    }
    show("merge", "09    /    СЛИЯНИЕ");
    lens.yaw = 12;
    lens.pitch = 3;
    lens.mode = Surface;
    lens.zoom = 1.29f;
    lens.pan = {0, -.02};
    for (int i = 0; i < 240; ++i) {
        int frame = i < 32    ? 0
                    : i < 105 ? qRound((i - 32) * 28. / 73.)
                              : qRound(28 + (i - 105) * (sim.size() - 29) / 134.);
        sim.seek(frame);
        lens.yaw = 12 + 37 * smooth(i / 240.);
        if (i > 52)
            follow(.63);
        caption = i < 100 ? "Два фрагмента воды получили встречные скорости."
                          : "При контакте образуется общее скопление. Форма меняется сама.";
        emitFrame();
    }
    show("silicon", "10    /    КРЕМНИЙ");
    lens.color = Order;
    chart = 2;
    lens.zoom = .71f;
    for (int i = 0; i < 240; ++i) {
        sim.seek(qRound(smooth((i - 20) / 198.) * (sim.size() - 1)));
        lens.yaw = 4 + i * .138f;
        lens.pitch = 13. + 7 * std::sin(i * .018);
        caption = i < 71    ? "Образец начинается с кристаллической решётки."
                  : i < 148 ? "Плавление при нагреве. Золотой цвет отмечает локальный порядок."
                            : "После быстрой закалки прежняя решётка не восстановилась.";
        emitFrame();
    }
    gameStart(2);
    chapter = "11    /    ИГРОВЫЕ ЗАДАЧИ";
    sim.previous.reset();
    lens.chamber = false;
    for (int i = 0; i < 110; ++i) {
        if (i == 15)
            setTarget(365);
        if (i >= 15 && !game.won) {
            sim.step(44);
            afterStep();
        }
        caption = game.won ? "Цель достигнута. Капля сохранилась после таяния."
                           : "Задача игрока — растопить лёд и сохранить каплю.";
        lens.yaw += .27f;
        emitFrame();
    }
    return std::fflush(stdout) == 0 ? 0 : 1;
}
} // namespace matter
