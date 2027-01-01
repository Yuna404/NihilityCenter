#include "recap.h"

#include "configtext.h"
#include "gaming.h"
#include "protons.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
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

// Several people can use this Steam: the settings of the last one who played.
QFileInfo person(const QString &steam)
{
    QFileInfo newest;
    if (!steam.isEmpty())
        for (const QFileInfo &one : QDir(steam + u"/userdata"_s).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (const QFileInfo file(one.filePath() + u"/config/localconfig.vdf"_s); file.exists() && (!newest.exists() || file.lastModified() > newest.lastModified()))
                newest = file;
    return newest;
}

// The names and the pictures of the first games.
QVariantList dressed(QVariantList top, const QVariantList &games)
{
    const QString steam = Protons::steamFolder();
    for (QVariant &entry : top) {
        QVariantMap game = entry.toMap();
        const QString id = game[u"id"_s].toString();
        // Steam only gives a name on the disk to the ones that are installed. The picture stays longer.
        const auto known = std::ranges::find_if(games, [&id](const QVariant &one) { return one.toMap()[u"id"_s].toString() == id; });
        game[u"name"_s] = known == games.end() ? QString() : known->toMap()[u"name"_s].toString();
        game[u"banner"_s] = Gaming::banner(steam, id);
        entry = game;
    }
    return top;
}

QVariantList firsts(const QList<Recap::Played> &list)
{
    QVariantList top;
    for (const Recap::Played &game : list.first(std::min<qsizetype>(3, list.size())))
        top << QVariantMap { { u"id"_s, game.id }, { u"minutes"_s, game.minutes } };
    return top;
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
    const QFileInfo settings = person(Protons::steamFolder());
    const QList<Played> list = settings.exists() ? played(ConfigText::readText(settings.filePath())) : QList<Played>();
    if (list.isEmpty())
        return {};
    const qint64 lately = QDateTime::currentDateTime().addYears(-1).toSecsSinceEpoch();
    const int launched = int(std::ranges::count_if(list, [lately](const Played &game) { return game.last >= lately; }));
    qint64 minutes = 0;
    qint64 recent = 0;
    for (const Played &game : list) {
        minutes += game.minutes;
        recent += game.recent;
    }
    return { { u"minutes"_s, minutes }, { u"recent"_s, recent }, { u"count"_s, int(list.size()) }, { u"title"_s, title(list, launched) },
        { u"share"_s, double(list.first().minutes) / double(minutes) }, { u"top"_s, dressed(firsts(list), games) } };
}

// ---- Steam Replay ---- //

QVariantMap Recap::readReplay(const QJsonObject &answer)
{
    const QJsonObject stats = answer["response"_L1]["stats"_L1]["playtime_stats"_L1].toObject();
    const qint64 minutes = stats["total_stats"_L1]["total_playtime_seconds"_L1].toInteger() / 60;
    if (minutes <= 0)
        return {};
    QList<Played> list; // only the first ten have their exact time
    for (const QJsonValue &game : stats["games"_L1].toArray())
        if (const qint64 seconds = game["stats"_L1]["total_playtime_seconds"_L1].toInteger(); seconds > 0)
            list << Played { QString::number(game["appid"_L1].toInteger()), seconds / 60, 0, 0 };
    if (list.isEmpty())
        return {};
    std::ranges::stable_sort(list, std::greater(), &Played::minutes);
    const QJsonArray all = stats["game_summary"_L1].toArray();
    const int count = int(std::count_if(all.begin(), all.end(), [](const QJsonValue &game) { return !game["demo"_L1].toBool() && !game["playtest"_L1].toBool(); }));
    const double share = double(list.first().minutes) / double(minutes);
    // The rest of the time, so that the first game keeps its real share.
    qint64 rest = minutes;
    for (const Played &game : list)
        rest -= game.minutes;
    QList<Played> whole = list;
    if (rest > 0)
        whole << Played { {}, rest, 0, 0 };
    return { { u"minutes"_s, minutes }, { u"count"_s, std::max(count, int(list.size())) }, { u"streak"_s, stats["playtime_streak"_L1]["longest_consecutive_days"_L1].toInt() },
        { u"title"_s, title(whole, count) }, { u"share"_s, share }, { u"top"_s, firsts(list) } };
}

void Recap::finish(const QString &state)
{
    m_state = state;
    emit changed();
}

void Recap::ask(const QVariantList &games)
{
    if (m_state == "loading"_L1)
        return;
    // The folder of a person has the number of their account, the public one starts higher.
    const qulonglong account = person(Protons::steamFolder()).dir().path().section(u'/', -2, -2).toULongLong();
    if (account == 0)
        return finish(u"none"_s);
    finish(u"loading"_s);
    QNetworkRequest request(QUrl(qEnvironmentVariable("NIHILITY_CENTER_STEAM", u"https://api.steampowered.com"_s)
        + u"/ISaleFeatureService/GetUserYearInReview/v1/?steamid=%1&year=%2"_s.arg(account + 76561197960265728ULL).arg(lastYear())));
    request.setHeader(QNetworkRequest::UserAgentHeader, u"nihility-center"_s);
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, games] {
        reply->deleteLater();
        if (reply->rawHeader("x-eresult") == "15") // access denied
            return finish(u"private"_s);
        const QJsonDocument answer = QJsonDocument::fromJson(reply->readAll());
        if (reply->error() != QNetworkReply::NoError || !answer.isObject())
            return finish(u"failed"_s);
        m_replay = readReplay(answer.object());
        if (m_replay.isEmpty())
            return finish(u"none"_s);
        m_replay[u"top"_s] = dressed(m_replay[u"top"_s].toList(), games);
        finish(u"ready"_s);
    });
}

QString Recap::file(int year)
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (folder.isEmpty() || !QDir().mkpath(folder))
        return {};
    const QString start = folder + (year > 0 ? u"/nihility-retro-"_s + QString::number(year) : u"/nihility-steam"_s);
    QString path = start + u".png"_s;
    for (int i = 2; QFileInfo::exists(path); ++i)
        path = start + u'-' + QString::number(i) + u".png"_s;
    return path;
}
