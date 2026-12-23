void stFileAction(int choice) {
    auto &w = *studio;
    w.stop();
    QString path;
    if (choice == 0) {
        path = QFileDialog::getOpenFileName(this, "Открыть опыт или геометрию", QString(),
                                            "AXIOM и XYZ (*.axiom *.xyz);;Все файлы (*)");
    } else {
        auto base =
            QStringList{"", "study.axiom", "structure.xyz", "trajectory.xyz", "energy.csv", "modes.csv"}.at(
                choice);
        auto ext = QFileInfo(base).suffix();
        path = QFileDialog::getSaveFileName(this, "Сохранить", base, ext.toUpper() + " (*." + ext + ")");
        if (!path.isEmpty() && QFileInfo(path).suffix().isEmpty())
            path += "." + ext;
    }
    if (!path.isEmpty())
        try {
            if (choice == 0)
                w.openStudy(path);
            if (choice == 1)
                w.saveStudy(path);
            if (choice == 2 || choice == 3)
                w.exportXYZ(path, choice == 3);
            if (choice == 4 || choice == 5)
                w.exportCSV(path, choice == 5);
            if (choice)
                w.tell("Сохранено   ·   " + QFileInfo(path).fileName());
        } catch (const std::exception &e) {
            w.tell(QString::fromUtf8(e.what()));
        }
    stRefresh();
}
void stFiles() {
    auto &w = *studio;
    ticker.stop();
    QStringList items = {"Открыть опыт или XYZ              Ctrl+O",
                         "Сохранить опыт                         Ctrl+S", "Геометрия   ·   XYZ",
                         "Траектория   ·   XYZ", "Энергия и время   ·   CSV"};
    if (w.spectrumReady())
        items << "Частоты и смещения   ·   CSV";
    stMenu({width() - side + 19, 52}, items, [this](int i) { stFileAction(i); });
    ticker.start();
}
