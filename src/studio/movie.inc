// The movie drives the same edit commands, solver and shader as the live UI.
// No precomputed trajectories or video assets are needed.
int stMovie() {
    ticker.stop();
    setPage(4);
    resize(1280, 800);
    cursor = {-1, -1};
    auto &w = *studio;
    auto smooth = [](double t) {
        t = std::clamp(t, 0., 1.);
        return t * t * (3. - 2. * t);
    };
    auto runToPause = [&] {
        for (int j = 0; j < 550 && w.busy(); j++)
            w.advance();
        if (w.busy())
            throw std::runtime_error("Demo failed to converge");
    };
    for (int i = 0; i < 1200; ++i) {
        int group = i / 240, local = i % 240;
        stChapter =
            QStringList{"01   Сборка", "02   Ядра", "03   Электроны", "04   Спектр", "05   Запись"}[group];
        if (group == 0) {
            if (!local)
                w.load(0);
            if (local < 75) {
                w.lens.yaw = -.58 + .91 * smooth(local / 77.);
                stCaption = "В мастерской можно собрать свою молекулу";
            } else {
                const auto &source = chem::presets().at(10).atoms;
                if (local == 75) {
                    w.load(chem::presets().size() - 1);
                    w.name = "Сборка воды";
                    w.lens.fit(source, false);
                    w.lens.target = {0, -.38, 0};
                    w.lens.span = 4.56;
                    w.element = 4;
                    w.insert(source.at(0).r);
                    w.labels = true;
                }
                if (local == 118 || local == 160) {
                    w.element = 0;
                    w.insert(source.at(local == 118 ? 1 : 2).r);
                }
                w.name = "Сборка воды";
                if (local == 191) {
                    w.tool = chem::Workshop::Move;
                    w.selected = 0;
                    w.forces = true;
                }
                stCaption = local < 118   ? "Размещаем кислород"
                            : local < 191 ? "Добавляем два атома водорода"
                                          : "Стрелки показывают силы на ядрах";
            }
        } else if (group == 1) {
            if (!local) {
                w.relax();
                w.labels = false;
            }
            if (local <= 90) {
                if (local % 5 == 0 && w.busy())
                    w.advance();
                w.lens.zoom = 1. + .72 * smooth(local / 86.);
                stCaption = "На каждом шаге поиска уменьшаем энергию";
            } else if (local < 153) {
                if (w.busy())
                    runToPause();
                w.forces = false;
                w.tool = chem::Workshop::Measure;
                w.measure = {1, 0, 2};
                stCaption = "Измеряем равновесную геометрию в GFN2-xTB";
            } else {
                if (local == 153) {
                    w.warm(300);
                    w.tool = chem::Workshop::Move;
                    w.forces = true;
                    w.play();
                }
                for (int j = 0; j < 3; j++)
                    w.advance();
                stCaption = "Даём ядрам начальные скорости при 300 K";
            }
        } else if (group == 2) {
            if (local == 0) {
                w.stop();
                w.load(0);
                stChooseTab(1);
                w.moView = false;
                w.section = false;
            }
            if (local < 84) {
                w.lens.yaw = -.72 + 1.2 * smooth(local / 86.);
                w.densityIso = .030 - .016 * smooth(local / 80.);
                stCaption = "Облако валентных электронов этанола";
            } else if (local < 181) {
                if (local == 84) {
                    w.load(9);
                    w.moView = true;
                    w.moOffset = 0;
                }
                w.lens.yaw = -.38 + .78 * smooth((local - 84) / 96.);
                w.lens.pitch = .51 + .53 * smooth((local - 84) / 96.);
                stCaption = "Разные знаки волновой функции показаны двумя цветами";
            } else {
                if (local == 181) {
                    w.load(1);
                    w.moView = false;
                    w.section = true;
                    w.showNuclei = false;
                    w.densityIso = .018;
                }
                w.cut = .62 * (1. - smooth((local - 181) / 53.));
                stCaption = "Сечение плотности через молекулу воды";
            }
        } else if (group == 3) {
            if (!local) {
                w.load(1);
                stChooseTab(2);
                w.vibrate();
                runToPause();
                w.choose(0);
            }
            if (local == 84)
                w.changeIsotope(true);
            if (local == 171)
                w.choose(2);
            w.animate();
            stCaption = local < 84    ? "Выбираем изгиб молекулы H₂O"
                        : local < 171 ? "Дейтерий тяжелее. Частота изгиба становится ниже."
                                      : "Асимметричное растяжение двух связей O–D";
        } else {
            if (local == 0) {
                w.demoBranch();
                w.seek(0);
                w.replay();
            }
            if (local < 150) {
                for (int k = 0; k < 4 && w.busy(); k++)
                    w.advance();
                stCaption = "Один старт, два опыта. На 12 фс включаем трение.";
            } else if (local < 196) {
                w.seek(600 - qRound(480 * smooth((local - 150) / 45.)));
                stCaption = "Возвращаемся к моменту разделения траекторий";
            } else {
                if (local == 196)
                    w.swapBranch();
                w.seek(120 + qRound(340 * smooth((local - 196) / 38.)));
                stCaption = "Без трения полная энергия почти постоянна";
            }
        }
        w.message.clear();
        stDirty = true;
        auto image = grab().toImage().convertToFormat(QImage::Format_RGBA8888);
        if (image.size() != QSize(1280, 800) ||
            std::fwrite(image.constBits(), 1, image.sizeInBytes(), stdout) != size_t(image.sizeInBytes()))
            return 2;
    }
    return 0;
}
