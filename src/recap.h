#pragma once

#include <QDate>
#include <QObject>
#include <QVariant>

// The year of a player, from what Steam already keeps on this computer: nothing is watched, asked on the internet or sent.
// Steam only keeps the whole time of each game, and the last day it was played. So the hours are the ones since the beginning.
class Recap : public QObject {
    Q_OBJECT

public:
    struct Played {
        QString id;
        qint64 minutes = 0; // since the beginning
        qint64 recent = 0; // in the last two weeks
        qint64 last = 0; // when it was last played, in seconds
    };

    explicit Recap(QObject *parent = nullptr) : QObject(parent) {}

    // year, minutes, recent, count (games with some time), launched (since January of this year), title,
    // share (of the first game, 0 to 1) and top: id, name, banner, minutes. Empty when Steam has nothing. The games come from Gaming::games().
    Q_INVOKABLE static QVariantMap read(const QVariantList &games);
    // A new file for the picture, in the folder of the pictures. Empty when there is no such folder.
    Q_INVOKABLE static QString file(int year);

    // The games of a localconfig.vdf.
    static QList<Played> played(const QString &text);
    // Until the end of February, it is about the year that just ended.
    static int year(const QDate &today) { return today.month() < 3 ? today.year() - 1 : today.year(); }
    // "faithful", "legend", "explorer", "fire", "beginner" or "player"
    static QString title(const QList<Played> &games, int launched);
};
