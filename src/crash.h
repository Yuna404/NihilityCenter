#pragma once

#include <QDateTime>
#include <QObject>
#include <QVariant>

#include <functional>

// Why a game of Steam crashes or does not start, in a form that the window can put in simple words: "cr-" in qml/Tr.qml.
// It reads what this computer already wrote: the logs of the system, the settings of Steam, and the log of Proton when there is one.
class Crash : public QObject {
    Q_OBJECT
    // The game it is about.
    Q_PROPERTY(QString game READ game NOTIFY changed)
    // "", "looking" or "done"
    Q_PROPERTY(QString state READ state NOTIFY changed)
    // key, subject (a program, a file...) and when (in milliseconds, or 0), the surest one first.
    Q_PROPERTY(QVariantList found READ found NOTIFY changed)
    // When the log of Proton that was read was written, in milliseconds. 0 without a log.
    Q_PROPERTY(double log READ log NOTIFY changed)

public:
    explicit Crash(QObject *parent = nullptr) : QObject(parent) {}

    QString game() const { return m_game; }
    QString state() const { return m_state; }
    QVariantList found() const { return m_found; }
    double log() const { return m_log; }

    Q_INVOKABLE void look(const QString &id);
    // A trial starts: the log of before does not count anymore.
    Q_INVOKABLE void forget(const QString &id);
    // True once the game that wrote its log is closed.
    Q_INVOKABLE bool over(const QString &id) const;
    // For somebody who can help: shown is what the person reads in the window.
    Q_INVOKABLE void copy(const QString &name, const QString &shown) const;

    // ---- What the texts say ---- //

    static QVariantList readLog(const QString &text);
    // Lines of "journalctl -o json".
    static QVariantList readJournal(const QByteArray &lines);
    // Answers of "coredumpctl --json=short", for the programs of this folder.
    static QVariantList readDumps(const QByteArray &json, const QString &folder);
    // The launch options of a game, in a localconfig.vdf.
    static QString launchOptions(const QString &text, const QString &id);
    // The programs of these options that are not there.
    static QStringList missing(const QString &options, const std::function<bool(const QString &)> &there);
    // The lines of a log of Proton that help, without the thousands of others.
    static QString excerpt(const QString &text);

signals:
    void changed();

private:
    QString m_game;
    QString m_state;
    QVariantList m_found;
    double m_log = 0;
};
