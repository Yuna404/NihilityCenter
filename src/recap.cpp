#include "recap.h"

#include "configtext.h"
#include "gaming.h"
#include "protons.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>
#include <numeric>

using namespace Qt::StringLiterals;

namespace {

// The words and the braces of a file of Steam. A quote can be written \" inside a word.
QStringList tokens(const QString &text)
{
    QStringList list;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text[i] == u'{' || text[i] == u'}') {
            list << text[i];
        } else if (text[i] == u'"') {
            QString word = u"\""_s; // so that a word is never taken for a brace
            for (++i; i < text.size() && text[i] != u'"'; ++i) {
                if (text[i] == u'\\' && i + 1 < text.size())
                    ++i;
                word += text[i];
            }
            list << word;
        }
    }
    return list;
}

} // namespace

QList<Recap::Played> Recap::played(const QString &text)
{
    static const QStringList place { u"software"_s, u"valve"_s, u"steam"_s, u"apps"_s };
    QList<Played> games;
    QStringList inside; // the names of the groups around, the first one is the whole file
    const QStringList list = tokens(text);
    for (qsizetype i = 0; i < list.size(); ++i) {
        if (list[i] == "}"_L1) {
            if (!inside.isEmpty())
                inside.removeLast();
            continue;
        }
        if (list[i] == "{"_L1 || i + 1 >= list.size())
            continue;
        const QString name = list[i].mid(1);
        const QString value = list[++i];
        const bool here = inside.size() >= 5 && inside.sliced(1, 4) == place;
        if (value == "{"_L1) {
            if (here && inside.size() == 5)
                games << Played { name, 0, 0, 0 };
            inside << name.toLower();
        } else if (value == "}"_L1) {
            --i; // a name without a value
        } else if (here && inside.size() == 6 && !games.isEmpty()) {
            const qint64 number = value.mid(1).toLongLong();
            if (name.compare("Playtime"_L1, Qt::CaseInsensitive) == 0)
                games.last().minutes = number;
            else if (name.compare("Playtime2wks"_L1, Qt::CaseInsensitive) == 0)
                games.last().recent = number;
            else if (name.compare("LastPlayed"_L1, Qt::CaseInsensitive) == 0)
                games.last().last = number;
        }
    }
    games.removeIf([](const Played &game) { return game.minutes <= 0 || game.id == "228980"_L1; }); // the last one is a part of Steam
    std::ranges::stable_sort(games, std::greater(), &Played::minutes);
    return games;
}

QString Recap::title(const QList<Played> &games, int launched)
{
    const auto sum = [&games](qint64 Played::*part) { return std::accumulate(games.begin(), games.end(), qint64(0), [part](qint64 all, const Played &game) { return all + game.*part; }); };
    const qint64 minutes = sum(&Played::minutes);
    if (minutes < 60 * 60)
        return u"beginner"_s;
    if (games.first().minutes * 5 >= minutes * 2)
        return u"faithful"_s;
    if (sum(&Played::recent) >= 40 * 60)
        return u"fire"_s;
    if (launched >= 20)
        return u"explorer"_s;
    return minutes >= 2000 * 60 ? u"legend"_s : u"player"_s;
}

QVariantMap Recap::read(const QVariantList &games)
{
    const QString steam = Protons::steamFolder();
    if (steam.isEmpty())
        return {};
    // Several people can use this Steam: the last one who played.
    QFileInfo newest;
    for (const QFileInfo &person : QDir(steam + u"/userdata"_s).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (const QFileInfo file(person.filePath() + u"/config/localconfig.vdf"_s); file.exists() && (!newest.exists() || file.lastModified() > newest.lastModified()))
            newest = file;
    if (!newest.exists())
        return {};
    const QList<Played> list = played(ConfigText::readText(newest.filePath()));
    if (list.isEmpty())
        return {};

    const int year = Recap::year(QDate::currentDate());
    const qint64 january = QDate(year, 1, 1).startOfDay().toSecsSinceEpoch();
    const int launched = int(std::ranges::count_if(list, [january](const Played &game) { return game.last >= january; }));
    qint64 minutes = 0;
    qint64 recent = 0;
    for (const Played &game : list) {
        minutes += game.minutes;
        recent += game.recent;
    }
    QVariantList top;
    for (const Played &game : list.first(std::min<qsizetype>(3, list.size()))) {
        // Steam only gives a name on the disk to the ones that are installed. The picture stays longer.
        const auto known = std::ranges::find_if(games, [&game](const QVariant &one) { return one.toMap()[u"id"_s].toString() == game.id; });
        top << QVariantMap { { u"id"_s, game.id }, { u"name"_s, known == games.end() ? QString() : known->toMap()[u"name"_s].toString() }, { u"banner"_s, Gaming::banner(steam, game.id) }, { u"minutes"_s, game.minutes } };
    }
    return { { u"year"_s, year }, { u"minutes"_s, minutes }, { u"recent"_s, recent }, { u"count"_s, int(list.size()) }, { u"launched"_s, launched },
        { u"title"_s, title(list, launched) }, { u"share"_s, double(list.first().minutes) / double(minutes) }, { u"top"_s, top } };
}

QString Recap::file(int year)
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (folder.isEmpty() || !QDir().mkpath(folder))
        return {};
    const QString start = folder + u"/nihility-retro-"_s + QString::number(year);
    QString path = start + u".png"_s;
    for (int i = 2; QFileInfo::exists(path); ++i)
        path = start + u'-' + QString::number(i) + u".png"_s;
    return path;
}
