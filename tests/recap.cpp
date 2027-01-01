#include "../src/recap.h"

#include <QJsonDocument>
#include <QtTest>

using namespace Qt::StringLiterals;

class TestRecap : public QObject {
    Q_OBJECT

private slots:
    void readsSteam()
    {
        QFile file(QFINDTESTDATA("localconfig.vdf"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QList<Recap::Played> games = Recap::played(QString::fromUtf8(file.readAll()));
        QCOMPARE(games.size(), 2);
        QCOMPARE(games[0].id, u"730"_s);
        QCOMPARE(games[1].minutes, 60);
        QCOMPARE(games[1].recent, 5);
        QCOMPARE(games[1].last, 100);
        QVERIFY(Recap::played(u"\"UserLocalConfigStore\" { \"Software\" { \"Valve\""_s).isEmpty());
        QVERIFY(Recap::played(u"}}}{{\""_s).isEmpty());
    }

    void year()
    {
        QCOMPARE(Recap::year(QDate(2027, 1, 1)), 2026);
        QCOMPARE(Recap::year(QDate(2026, 12, 31)), 2026);
        QCOMPARE(Recap::year(QDate(2026, 12, 1)), 2025);
        QCOMPARE(Recap::year(QDate(2027, 6, 1)), 2026);
    }

    void readsReplay()
    {
        const auto read = [](const char *text) { return Recap::readReplay(QJsonDocument::fromJson(text).object()); };
        const QVariantMap year = read(R"({"response":{"stats":{"playtime_stats":{"total_stats":{"total_playtime_seconds":720000},
            "games":[{"appid":10,"stats":{"total_playtime_seconds":36000}},{"appid":730,"stats":{"total_playtime_seconds":360000}}],
            "playtime_streak":{"longest_consecutive_days":9},"game_summary":[{"appid":730},{"appid":10},{"appid":20},{"appid":30,"demo":true}]}}}})");
        QCOMPARE(year[u"minutes"_s].toInt(), 12000);
        QCOMPARE(year[u"count"_s].toInt(), 3);
        QCOMPARE(year[u"streak"_s].toInt(), 9);
        QCOMPARE(year[u"share"_s].toDouble(), 0.5);
        QCOMPARE(year[u"title"_s].toString(), u"faithful"_s);
        QCOMPARE(year[u"top"_s].toList()[0].toMap()[u"id"_s].toString(), u"730"_s);
        QVERIFY(read(R"({"response":{}})").isEmpty());
        QVERIFY(read(R"({"response":{"stats":{"playtime_stats":{"total_stats":{"total_playtime_seconds":720000}}}}})").isEmpty());
    }

    void title()
    {
        const auto game = [](qint64 hours, qint64 recent = 0) { return Recap::Played { u"1"_s, hours * 60, recent * 60, 0 }; };
        QCOMPARE(Recap::title({ game(10) }, 1), u"beginner"_s);
        QCOMPARE(Recap::title({ game(100), game(50) }, 1), u"faithful"_s);
        QCOMPARE(Recap::title({ game(100) }, 1), u"faithful"_s);
        QCOMPARE(Recap::title({ game(100, 40), game(90), game(90) }, 1), u"fire"_s);
        QCOMPARE(Recap::title({ game(100), game(90), game(90) }, 20), u"explorer"_s);
        QCOMPARE(Recap::title({ game(900), game(900), game(900) }, 3), u"legend"_s);
        QCOMPARE(Recap::title({ game(100), game(90), game(90) }, 3), u"player"_s);
    }
};

QTEST_GUILESS_MAIN(TestRecap)
#include "recap.moc"
