#pragma once

#include <QObject>
#include <QVariant>

// The shaders that the graphics card already prepared: the cache of its driver, and the ones that Steam keeps for each game.
// They can be deleted, the games make them again, with stutters meanwhile.
class Shaders : public QObject {
    Q_OBJECT
    // "" before the first look, "measuring", "clearing" or "ready"
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(double driver READ driver NOTIFY changed) // bytes
    Q_PROPERTY(QStringList folders READ folders NOTIFY changed) // of the driver
    Q_PROPERTY(QVariantList games READ games NOTIFY changed) // id, name ("" when it is not installed anymore) and size, the largest first
    // A game runs, or Steam prepares shaders right now: nothing is deleted.
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(double freed READ freed NOTIFY changed) // by the last clear(), or -1

public:
    explicit Shaders(QObject *parent = nullptr);

    QString state() const { return m_state; }
    double driver() const { return m_driver; }
    QStringList folders() const { return m_folders; }
    QVariantList games() const { return m_games; }
    bool playing() const { return m_playing; }
    double freed() const { return m_freed; }
    bool busy() const { return m_state == QLatin1StringView("clearing"); }

    Q_INVOKABLE void measure();
    // Looks again if a game runs.
    Q_INVOKABLE bool look();
    // "driver", "steam" for all its games, or the number of one game.
    Q_INVOKABLE void clear(const QString &what);

    static QStringList driverFolders();
    // The folder "steamapps" of each disk that Steam uses.
    static QStringList libraries();
    // True while a game runs, or while Steam prepares one.
    static bool gameRuns();

signals:
    void changed();

private:
    void run(const QString &state, const QString &what);

    QString m_state;
    double m_driver = 0;
    QStringList m_folders;
    QVariantList m_games;
    bool m_playing = false;
    double m_freed = -1;
};
