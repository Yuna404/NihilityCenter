#include "../src/updates.h"

#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestUpdates : public QObject {
    Q_OBJECT

private slots:
    void prepare()
    {
        QTemporaryDir home;
        qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
        QFile lock(home.filePath(u"flake.lock"_s));
        QVERIFY(lock.open(QIODevice::WriteOnly));
        lock.write(R"({"root":"root","nodes":{"root":{"inputs":{"nihilityos":"os"}},"os":{"locked":{}}}})");
        lock.close();

        Updates updates(home.path());
        qputenv("NIHILITY_CENTER_PREPARE", "/nowhere");
        QVERIFY(!updates.canPrepare()); // an older NihilityOS
        qputenv("NIHILITY_CENTER_PREPARE", "/proc/self/exe");
        QVERIFY(updates.canPrepare() && !updates.prepare());
        QVERIFY(!Updates(u"/nowhere"_s).canPrepare()); // another NixOS

        updates.setPrepare(true);
        QVERIFY(updates.prepare());
        QFile choice(home.filePath(u"nihilityos/updates"_s));
        QVERIFY(choice.open(QIODevice::ReadOnly));
        QCOMPARE(choice.readAll(), QByteArray("advance\n"));
        updates.setPrepare(false);
        QVERIFY(!updates.prepare());
    }
};

QTEST_GUILESS_MAIN(TestUpdates)
#include "updates.moc"
