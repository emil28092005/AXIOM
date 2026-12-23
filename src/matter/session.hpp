#pragma once
#include "view.hpp"
#include <QJsonObject>
#include <QString>
#include <future>
#include <optional>

namespace matter {
struct Moment {
    QByteArray bytes;
    ax_stats s{};
    double target = 0, tau = 0;
};
struct Track {
    QString name;
    std::vector<Moment> history;
    int index = 0;
    QJsonObject view;
};
struct Update {
    Snapshot data;
    QByteArray bytes;
    double milliseconds = 0;
    uint32_t steps = 0;
};
class Session {
    Handle state;
    std::future<Update> pending;
    void append(QByteArray bytes);
    void replace(Track t, Handle w);
    void fork();
    void accept(Update update);

  public:
    Snapshot now;
    Track film;
    std::optional<Track> previous;
    double msPerStep = .2;
    Session();
    ~Session();
    bool busy() const { return pending.valid(); }
    bool ready() const;
    void request(uint32_t n);
    void finish();
    void step(uint32_t n);
    void start(ax_config c, QString title);
    void seek(int index);
    void swap();
    void bath(double target, double tau);
    void box(double size, uint32_t boundary, bool scale);
    unsigned apply(ax_brush brush);
    void import(const QByteArray &save, QString title);
    void updateSites(const std::vector<ax_body> &bodies);
    void load(const QString &path, bool single = false);
    void openSample(QString slug, bool single = false);
    void saveFile(const QString &path, bool history, const QJsonObject &view = {}) const;
    void exportCsv(const QString &path) const;
    void exportXyz(const QString &path, bool all) const;
    static QString sample(QString slug);
    const Moment &at() const { return film.history.at(film.index); }
    int size() const { return int(film.history.size()); }
    static constexpr int memoryBudget = 40 * 1024 * 1024;
};
struct Mission {
    int index = -1;
    int phase = 0;
    double since = -1, hold = 0;
    bool won = false;
    static double duration(int index);
    void begin(int id, Session &sim);
    void observe(const Snapshot &s);
    static QString title(int id);
    QString text() const;
    QString suggestion() const;
    double progress(const Snapshot &s) const;
    bool active() const { return index >= 0 && !won; }
};
} // namespace matter
