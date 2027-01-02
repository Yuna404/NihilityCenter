#pragma once

#include <QDate>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QVariant>

// The hours of a player. On this computer, Steam only keeps the whole time of each game: that is "since the beginning", never a year.
// The hours of one year come from Steam Replay, asked to Steam when the person wants it. Steam only answers when that Replay is public.
class Recap : public QObject {
    Q_OBJECT
    // "", "loading", "ready", "private" (this Replay is not public), "none" (Steam has nothing for this year) or "failed"
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QVariantMap replay READ replay NOTIFY changed) // like read(), for one year, with streak (days)
    Q_PROPERTY(int year READ lastYear CONSTANT) // of the last Replay

public:
    struct Played {
        QString id;
        qint64 minutes = 0; // since the beginning
        qint64 recent = 0; // in the last two weeks
        qint64 last = 0; // when it was last played, in seconds
    };

    explicit Recap(QObject *parent = nullptr) : QObject(parent) {}

    QString state() const { return m_state; }
    QVariantMap replay() const { return m_replay; }
    static int lastYear() { return year(QDate::currentDate()); }

    Q_INVOKABLE void ask(const QVariantList &games);
    // minutes, recent, count (games with some time), title, share (of the first game, 0 to 1)
    // and top: id, name, banner, minutes. Empty when Steam has nothing. The games come from Gaming::games().
    Q_INVOKABLE static QVariantMap read(const QVariantList &games);
    // A new file for the picture, in the folder of the pictures. Year 0 is since the beginning. Empty when there is no such folder.
    Q_INVOKABLE static QString file(int year);

    // The games of a localconfig.vdf.
    static QList<Played> played(const QString &text);
    // Steam makes the Replay of a year in the middle of December.
    static int year(const QDate &today) { return today.month() == 12 && today.day() > 20 ? today.year() : today.year() - 1; }
    // The answer of Steam, like read() without the names and the pictures. Empty when it has no hours.
    static QVariantMap readReplay(const QJsonObject &answer);
    // "faithful", "legend", "explorer", "fire", "beginner" or "player"
    static QString title(const QList<Played> &games, int launched);

signals:
    void changed();

private:
    void finish(const QString &state);

    QNetworkAccessManager m_network;
    QString m_state;
    QVariantMap m_replay;
};
