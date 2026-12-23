#include "window.hpp"
#include "style.hpp"
#include <QComboBox>
#include <QSpinBox>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QCheckBox>
#include <QVBoxLayout>
#include <QStandardPaths>
#include <QProcess>
#include <QInputDialog>
#include <QDir>
#include <QApplication>
#include <QJsonArray>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

namespace matter {
namespace {
QString theme() {
    return "QDialog,QMenu,QComboBox QAbstractItemView{background:#121d2b;color:#eaf1ff;border:1px solid "
           "#293d54;}"
           "QMenu{padding:5px;font:14px 'Noto Sans';}"
           "QMenu::item{padding:9px 24px 9px 14px;border-radius:5px;}"
           "QMenu::item:selected,QComboBox "
           "QAbstractItemView::item:selected{background:#1d4748;color:#79efd8;}"
           "QMenu::separator{height:1px;margin:6px 5px;background:#35475a;}"
           "QDialog,QDialog *{font:14px 'Noto Sans';color:#eaf1ff;}"
           "QPushButton,QComboBox,QSpinBox,QDoubleSpinBox,QLineEdit{background:#1b2a3c;"
           "border:1px solid #324962;border-radius:6px;min-height:24px;padding:4px 9px;}"
           "QPushButton{padding:5px 16px;}QPushButton:default{background:#62e1c8;color:#05241f;}"
           "QPushButton:hover{border-color:#7eeed7;}QWidget:disabled{color:#60748d;}"
           "QComboBox QAbstractItemView{selection-background-color:#1d4748;selection-color:#73f2d4;}";
}
void configure(QDialog &box, QString name) {
    box.setWindowTitle("AXIOM   /   " + name);
    box.setStyleSheet(theme());
    box.setMinimumWidth(440);
}
QDialogButtonBox *dialogButtons(QDialog &dialog, QString positive) {
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(positive);
    buttons->button(QDialogButtonBox::Cancel)->setText("Отмена");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    return buttons;
}
} // namespace
void Window::pop(QPoint pos, QStringList labels, std::function<void(int)> run, int selected) {
    QMenu menu(this);
    menu.setStyleSheet(theme());
    for (int i = 0; i < labels.size(); i++) {
        if (labels[i] == "-") {
            menu.addSeparator();
            continue;
        }
        auto *choice =
            menu.addAction((selected >= 0 ? (i == selected ? "✓   " : "     ") : QString()) + labels[i]);
        choice->setData(i);
    }
    if (pos.y() > height() * .68)
        pos.setY(std::max(5, pos.y() - menu.sizeHint().height() - 4));
    pos.setX(std::clamp(pos.x(), 6, std::max(6, width() - menu.sizeHint().width() - 6)));
    if (auto *item = menu.exec(mapToGlobal(pos)))
        run(item->data().toInt());
    mouse = {-100, -100};
    drag = None;
    update();
}
void Window::toolsMenu(QPoint pos) {
    pop(
        pos, {"Притянуть", "Оттолкнуть", "Ластик", "Добавить частицы", "-", "Настроить кисть"},
        [this](int i) {
            if (i == 5)
                configureBrush();
            else
                setTool(i + AX_ATTRACT);
        },
        tool >= AX_ATTRACT ? tool - AX_ATTRACT : -1);
}
void Window::colorsMenu(QPoint pos) {
    pop(
        pos, {"По веществу", "По структуре", "По скорости"},
        [this](int i) {
            lens.color = i;
            refresh();
        },
        lens.color);
}
void Window::speedMenu(QPoint pos) {
    pop(
        pos, {"Один шаг за кадр", "До 8 шагов", "До 32 шагов", "До 96 шагов", "Максимум  ·  до 256 шагов"},
        [this](int i) {
            speed = i;
            update();
        },
        speed);
}
void Window::graphMenu(QPoint pos) {
    pop(
        pos,
        {"Температура и цель", "Полная энергия", light() ? "Число пар H₂" : "Доля с порядком",
         "Крупнейшая группа"},
        [this](int i) {
            chart = i;
            update();
        },
        chart);
}
void Window::presets(QPoint pos) {
    pop(pos,
        {"H    /   Образование четырёх H₂", "Ar   /   Газ, капля, кристалл", "H₂O   /   Из пара в каплю",
         "H₂O   /   Столкновение капель", "H₂O   /   Таяние льда", "Si   /   Плавление и закалка",
         "Ar   /   Партия из игры «Перенос»", "-", "Игровые задачи", "-", "H    /   Весь опыт от протонов",
         "H₂  /   Кристалл параводорода", "H₂  /   Одна атмосфера при 4,2 K",
         "H₂  /   Циклы охлаждения из случайной смеси", "-", "Самосборка   /   Новый опыт",
         "Самосборка   /   Готовый образец"},
        [this](int i) {
            if (i == 8)
                setTab(2);
            else if (i == 10)
                startJourney();
            else if (i == 11)
                startSolid();
            else if (i == 12)
                startPressure();
            else if (i == 13)
                startGrowth();
            else if (i == 15 || i == 16) {
                QStringList args{"--auto"};
                if (i == 16)
                    args << QFileInfo(Session::sample("hydrogen")).dir().filePath("connected");
                if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), args))
                    alert("Не удалось открыть окно самосборки", true);
            } else
                sample(
                    QStringList{"hydrogen", "argon", "water", "merge", "ice", "silicon", "transfer"}.at(i));
        });
}
void Window::fileMenu(QPoint pos) {
    pop(pos,
        {"Открыть файл     Ctrl+O", "Сохранить запись     Ctrl+S", "Сохранить состояние",
         "Данные графика   ·   CSV", "Координаты   ·   XYZ", "Траектория   ·   XYZ", "Снимок   ·   PNG", "-",
         "Предыдущая ветка      B"},
        [this](int i) {
            if (i == 8)
                compare();
            else
                files(i);
        });
}
void Window::saveScreenshot(QString path) {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || !grab().toImage().save(&f, "PNG") || !f.commit())
        throw std::runtime_error("Не удалось записать снимок");
}
void Window::files(int i) {
    stop();
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    if (i == 0) {
        auto path = QFileDialog::getOpenFileName(this, "Запись или состояние", dir,
                                                 "AXIOM (*.axr *.axm *.axq);;Все файлы (*)");
        if (!path.isEmpty())
            open(path);
        return;
    }
    auto ext = QStringList{"", "axr", "axm", "csv", "xyz", "xyz", "png"}.at(i);
    auto path = QFileDialog::getSaveFileName(
        this, "Сохранить", QDir(dir).filePath("AXIOM-" + QString::number(s.steps) + "." + ext),
        ext.toUpper() + " (*." + ext + ")");
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += "." + ext;
    if (i == 1 || i == 2)
        sim.saveFile(path, i == 1, viewJson());
    else if (i == 3)
        sim.exportCsv(path);
    else if (i == 4 || i == 5)
        sim.exportXyz(path, i == 5);
    else {
        notice.clear();
        mouse = {-100, -100};
        saveScreenshot(path);
    }
    alert("Сохранено   ·   " + QFileInfo(path).fileName());
}
QJsonObject Window::viewJson() const {
    return {{"yaw", lens.yaw},        {"pitch", lens.pitch},   {"zoom", lens.zoom},
            {"cut", lens.cut},        {"panX", lens.pan.x()},  {"panY", lens.pan.y()},
            {"cx", lens.center.x()},  {"cy", lens.center.y()}, {"cz", lens.center.z()},
            {"radius", lens.radii},   {"color", lens.color},   {"mode", lens.mode},
            {"box", lens.chamber},    {"axes", showAxes},      {"numbers", showTags},
            {"arrows", showVelocity}, {"chart", chart}};
}
void Window::readView() {
    const auto &v = sim.film.view;
    if (v.isEmpty())
        return;
    auto read = [&](QString k, double fallback, double low, double high) {
        double a = v[k].toDouble(fallback);
        return std::isfinite(a) && a >= low && a <= high ? a : fallback;
    };
    lens.yaw = read("yaw", 20, -360, 360);
    lens.pitch = read("pitch", 14, -90, 90);
    lens.zoom = read("zoom", 1, .22, 18);
    lens.cut = read("cut", 1, -.8, 1);
    lens.pan = {read("panX", 0, -3, 3), read("panY", 0, -3, 3)};
    lens.center = {float(read("cx", 0, -2 * c.box, 2 * c.box)), float(read("cy", 0, -2 * c.box, 2 * c.box)),
                   float(read("cz", 0, -2 * c.box, 2 * c.box))};
    lens.radii = read("radius", 1, .45, 1.5);
    lens.color = int(read("color", 0, 0, 2));
    lens.mode = int(read("mode", 0, 0, 2));
    chart = int(read("chart", 0, 0, 3));
    lens.chamber = v["box"].toBool(true);
    showAxes = v["axes"].toBool(true);
    showTags = v["numbers"].toBool();
    showVelocity = v["arrows"].toBool();
}
void Window::userNumber(QString title, QString label, double value, double low, double high, int places,
                        std::function<void(double)> done) {
    QInputDialog d(this);
    configure(d, title);
    d.setInputMode(QInputDialog::DoubleInput);
    d.setLabelText(label);
    d.setDoubleDecimals(places);
    d.setDoubleRange(low, high);
    d.setDoubleValue(value);
    d.setOkButtonText("Применить");
    d.setCancelButtonText("Отмена");
    if (d.exec() == QDialog::Accepted)
        done(d.doubleValue());
}
void Window::newScene(int material) {
    stop();
    QDialog d(this);
    configure(d, "Новая сцена");
    QFormLayout form(&d);
    form.setContentsMargins(25, 22, 25, 22);
    form.setSpacing(14);
    auto *mat = new QComboBox, *layout = new QComboBox, *boundary = new QComboBox;
    mat->addItems({"Аргон    ·   Ar", "Вода    ·   mW", "Кремний    ·   Si", "Водород    ·   H"});
    boundary->addItems({"Упругие стенки", "Периодические грани"});
    auto *count = new QSpinBox, *seed = new QSpinBox;
    seed->setRange(0, 2000000000);
    seed->setValue(1753);
    auto *temp = new QDoubleSpinBox, *length = new QDoubleSpinBox;
    temp->setSuffix(" K");
    temp->setDecimals(1);
    length->setDecimals(4);
    length->setSuffix(" Å");
    auto *bath = new QCheckBox("Термостат");
    bath->setChecked(true);
    auto *description = new QLabel;
    description->setWordWrap(true);
    description->setMinimumWidth(392);
    description->setStyleSheet("color:#a1b6cb;font-size:13px");
    auto *issue = new QLabel;
    issue->setStyleSheet("color:#ff9978;font-size:12px");
    issue->setWordWrap(true);
    issue->hide();
    auto *crystalCount = new QComboBox;
    form.addRow("Вещество", mat);
    form.addRow("Начало", layout);
    form.addRow("Частиц", count);
    form.addRow("Частиц", crystalCount);
    form.addRow("Сторона бокса", length);
    form.addRow("Границы", boundary);
    form.addRow("Температура", temp);
    form.addRow("Зерно генератора", seed);
    form.addRow("", bath);
    form.addRow(description);
    form.addRow(issue);
    auto *buttons = dialogButtons(d, "Создать");
    form.addRow(buttons);
    auto defaults = [&] {
        if (layout->currentIndex() < 0)
            return;
        int matId = mat->currentIndex(), kind = layout->currentData().toInt();
        ax_properties props;
        check(ax_properties_of(matId, &props));
        bool bulk = kind == AX_BULK;
        count->blockSignals(true);
        count->setRange(kind == AX_EMPTY   ? 0
                        : kind == AX_DROPS ? 2
                                           : 1,
                        kind == AX_EMPTY       ? 0
                        : matId == AX_HYDROGEN ? 8
                                               : AX_MAX_COUNT);
        count->setEnabled(kind != AX_EMPTY);
        form.setRowVisible(count, !bulk);
        form.setRowVisible(crystalCount, bulk);
        if (bulk) {
            count->setValue(matId == AX_ARGON ? 256 : 512);
            crystalCount->blockSignals(true);
            crystalCount->clear();
            for (int k = matId == AX_ARGON ? 4 : 2;; ++k) {
                int n = (matId == AX_ARGON ? 4 : 8) * k * k * k;
                if (n > AX_MAX_COUNT)
                    break;
                crystalCount->addItem(QString("%1    ·    %2 × %2 × %2 ячеек").arg(n).arg(k), n);
                if (n == count->value())
                    crystalCount->setCurrentIndex(crystalCount->count() - 1);
            }
            crystalCount->blockSignals(false);
        } else if (count->value() < 2 && matId != AX_HYDROGEN)
            count->setValue(256);
        count->blockSignals(false);
        ax_config c{};
        int status = ax_defaults(matId, kind, count->value(), &c);
        if (status != AX_OK) {
            issue->setText(ax_error());
            issue->show();
            return;
        }
        issue->hide();
        length->setRange(2 * props.sigma, 10000.);
        length->setValue(kind == AX_EMPTY ? props.sigma * 14 : c.box);
        boundary->setCurrentIndex(c.boundary);
        temp->setRange(0, props.maximum);
        temp->setValue(c.temperature);
        QString info =
            QStringList{"Атомы аргона. Парный потенциал, сдвинутый по силе.",
                        "Каждая частица представляет молекулу H₂O целиком.",
                        "Атомы кремния. Используется угловой потенциал.",
                        "До восьми атомов. Электронная энергия пересчитывается по их расположению."}
                .at(matId);
        if (bulk)
            info += " Число частиц равно " + QString(matId == AX_ARGON ? "4" : "8") + " × k³ для целого k.";
        description->setText(info);
    };
    auto choose = [&] {
        layout->blockSignals(true);
        layout->clear();
        layout->addItem("Случайное облако", AX_CLOUD);
        if (mat->currentIndex() != AX_HYDROGEN) {
            layout->addItem("Кристаллическое зерно", AX_CRYSTAL);
            layout->addItem("Два фрагмента", AX_DROPS);
            layout->addItem("Объёмный кристалл", AX_BULK);
        }
        layout->addItem("Пустой бокс", AX_EMPTY);
        layout->blockSignals(false);
        count->blockSignals(true);
        count->setRange(1, AX_MAX_COUNT);
        count->setValue(mat->currentIndex() == AX_HYDROGEN ? 8 : 256);
        count->blockSignals(false);
        defaults();
    };
    mat->setCurrentIndex(material < 0 ? int(c.material) : material);
    connect(mat, &QComboBox::currentIndexChanged, &d, choose);
    connect(layout, &QComboBox::currentIndexChanged, &d, defaults);
    connect(crystalCount, &QComboBox::currentIndexChanged, &d,
            [&] { count->setValue(crystalCount->currentData().toInt()); });
    connect(count, &QSpinBox::valueChanged, &d, [&] {
        int k = layout->currentData().toInt();
        if (k == AX_EMPTY)
            return;
        ax_config setting{};
        if (ax_defaults(mat->currentIndex(), k, count->value(), &setting) == AX_OK)
            length->setValue(setting.box);
    });
    choose();
    while (d.exec() == QDialog::Accepted) {
        try {
            ax_config setting{};
            check(ax_defaults(mat->currentIndex(), layout->currentData().toInt(), count->value(), &setting));
            setting.seed = seed->value();
            setting.temperature = temp->value();
            if (!bath->isChecked())
                setting.tau = 0;
            setting.box = length->value();
            setting.boundary = boundary->currentIndex();
            sim.start(setting,
                      mat->currentText().split("    ").front() + " · " + layout->currentText().toLower());
            clearGame();
            resetView(setting.layout == AX_CRYSTAL);
            if (!s.count)
                setTool(AX_ADD);
            return;
        } catch (const std::exception &e) {
            issue->setText(e.what());
            issue->show();
        }
    }
}
void Window::configureBrush() {
    QDialog d(this);
    configure(d, "Кисть");
    QFormLayout form(&d);
    form.setSpacing(15);
    form.setContentsMargins(22, 22, 22, 22);
    auto *r = new QDoubleSpinBox, *power = new QDoubleSpinBox, *z = new QDoubleSpinBox;
    r->setSuffix(" Å");
    r->setRange(.2 * m.spacing, 8 * m.spacing);
    r->setValue(radius * m.spacing);
    power->setRange(1, 100);
    power->setValue(strength * 100);
    power->setSuffix(" %");
    z->setRange(-85, 85);
    z->setValue(depth * 100);
    z->setSuffix(" %");
    form.addRow("Радиус", r);
    form.addRow("Сила", power);
    form.addRow("Смещение по глубине", z);
    auto *hint = new QLabel("Глубина отсчитывается от частицы под курсором или центра вида. Положительное "
                            "смещение направлено к камере.");
    hint->setMinimumWidth(390);
    hint->setWordWrap(true);
    form.addRow(hint);
    form.addRow(dialogButtons(d, "Готово"));
    if (d.exec() == QDialog::Accepted) {
        radius = r->value() / m.spacing;
        strength = power->value() / 100;
        depth = z->value() / 100;
        update();
    }
}
} // namespace matter
