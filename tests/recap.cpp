#include "../src/recap.h"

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
