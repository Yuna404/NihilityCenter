#pragma once

#include <QJsonValue>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QTimer>
#include <QVariant>

#include <functional>

// One monitor, as it runs or as it is asked.
struct Screen {
    struct Mode {
        int width = 0;
        int height = 0;
        int refresh = 0; // in mHz
        bool preferred = false;
        bool operator==(const Mode &) const = default;
        QString text() const;
    };
    QString name; // the port
    QString title;
    QStringList names; // the port, then the make, model and serial
    double inches = 0;
    QList<Mode> modes;

    bool enabled = true;
    Mode mode;
    double scale = 1;
    QString transform = QStringLiteral("normal");
    QPoint position;
    QString vrr; // empty when the monitor cannot do it
    QString hdr; // empty when the compositor cannot do it

    // The place it takes, once scaled and turned.
    QSize size() const;
    QRect area() const { return { position, size() }; }
};

// The monitors, when the session is Niri or Umbriel. A change is tried first: without an answer, the old settings come back.
class Screens : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString compositor READ compositor CONSTANT)
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    // "idle", "applying", "trying" or "saving"
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(int seconds READ seconds NOTIFY changed)
    // "", "unreachable", "refused", "locked", "broken" or "other"
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    explicit Screens(QObject *parent = nullptr);
    ~Screens() override;

    bool available() const { return !m_compositor.isEmpty(); }
    QString compositor() const { return m_compositor; }
    QString socket() const { return m_socket; }
    QVariantList items() const;
    bool dirty() const;
    QString state() const { return m_state; }
    int seconds() const { return m_seconds; }
    QString problem() const { return m_problem; }

    Q_INVOKABLE void refresh();
    // "enabled", "resolution", "refresh", "scale", "transform", "vrr" or "hdr"
    Q_INVOKABLE void set(const QString &name, const QString &key, const QVariant &value);
    Q_INVOKABLE void move(const QString &name, int x, int y);
    Q_INVOKABLE void reset();
    Q_INVOKABLE void apply();
    Q_INVOKABLE void keep();
    Q_INVOKABLE void undo();
    // Nihility Center goes away: puts everything back without waiting.
    void cancel();

    // Puts the screens side by side: no hole, no overlap. The mouse could not cross a hole.
    static void arrange(QList<Screen> *screens, const QString &moved = {});

    using Replies = QList<QJsonValue>; // undefined when the compositor refuses
    static Replies talk(const QString &socket, const QList<QByteArray> &requests);

signals:
    void changed();

private:
    void ask(const QList<QByteArray> &requests, const std::function<void(const Replies &)> &answer);
    bool niri() const { return m_compositor == QLatin1String("Niri"); }
    QByteArray question() const;
    QList<Screen> read(const Replies &replies) const;
    // What changes for each screen that changes.
    static QList<QPair<Screen, QVariantMap>> changes(const QList<Screen> &before, const QList<Screen> &after);
    QList<QByteArray> requests(const QList<Screen> &before, const QList<Screen> &after) const;
    QList<QByteArray> release(bool back) const;
    bool matches(const QList<Screen> &real) const;
    // Tells if the compositor finds an error in the configuration.
    void check(const std::function<void(bool)> &answer);
    void write();
    void settle(int tries);
    void restore();
    void putBack(const QString &problem);
    void finish(const QString &problem);
    void become(const QString &state);

    QString m_compositor;
    QString m_socket;
    QList<Screen> m_real; // what runs, or ran before the try
    QList<Screen> m_draft;
    QString m_state = QStringLiteral("idle");
    QString m_problem;
    int m_seconds = 0;
    int m_asked = 0; // an old answer is ignored
    bool m_reading = false;
    QTimer m_timer;
    QHash<QString, QString> m_sections; // of Umbriel: port, name in the configuration
    QMap<QString, QString> m_old; // the files as they were
};
