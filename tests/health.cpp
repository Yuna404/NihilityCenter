#include "../src/health.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestHealth : public QObject {
    Q_OBJECT

    static void write(const QString &path, const QByteArray &text)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
    }
    static QVariantMap first(const QVariantList &list) { return list.value(0).toMap(); }

private slots:
    void space()
    {
        constexpr qint64 giga = 1'000'000'000;
        QCOMPARE(Health::space(u"/"_s, 200 * giga, 1000 * giga)[u"state"_s], u"good"_s);
        QCOMPARE(Health::space(u"/"_s, 40 * giga, 1000 * giga)[u"state"_s], u"note"_s);
        QCOMPARE(Health::space(u"/"_s, 14 * giga, 60 * giga)[u"state"_s], u"note"_s);
        QCOMPARE(Health::space(u"/"_s, 4 * giga, 60 * giga)[u"state"_s], u"bad"_s);
    }
    void disks()
    {
        const auto disk = [](const QString &model, const QString &kind, const QVariantMap &values) {
            return Health::Interfaces { { u"org.freedesktop.UDisks2.Drive"_s, { { u"Model"_s, model } } }, { u"org.freedesktop.UDisks2."_s + kind, values } };
        };
        const QString ata = u"Drive.Ata"_s;
        const QString nvme = u"NVMe.Controller"_s;
        const QDBusObjectPath a(u"/a"_s), b(u"/b"_s);
        QVERIFY(Health::disks({}).isEmpty());
        // Never read: it is not said to be fine.
        QVERIFY(Health::disks({ { a, disk(u"USB"_s, ata, { { u"SmartUpdated"_s, 0ULL }, { u"SmartFailing"_s, false } }) } }).isEmpty());
        const QVariantMap well { { u"SmartUpdated"_s, 5ULL }, { u"SmartCriticalWarning"_s, QStringList() } };
        QCOMPARE(first(Health::disks({ { a, disk(u"SSD"_s, nvme, well) } }))[u"state"_s], u"good"_s);
        const QVariantList list = Health::disks({ { a, disk(u"SSD"_s, nvme, well) }, { b, disk(u"HDD  X"_s, ata, { { u"SmartUpdated"_s, 5ULL }, { u"SmartFailing"_s, true } }) } });
        QCOMPARE(list.size(), 1);
        QCOMPARE(first(list)[u"id"_s], u"disk-failing"_s);
        QCOMPARE(first(list)[u"name"_s], u"HDD X"_s);
        QCOMPARE(first(Health::disks({ { a, disk(u"SSD"_s, nvme, { { u"SmartUpdated"_s, 5ULL }, { u"SmartCriticalWarning"_s, QStringList { u"temperature"_s } } }) } }))[u"id"_s], u"disk-hot"_s);
    }
    void damage()
    {
        QTemporaryDir folder;
        write(folder.filePath(u"uuid/devinfo/1/error_stats"_s), "write_errs 0\nread_errs 0\nflush_errs 0\ncorruption_errs 0\ngeneration_errs 0\n");
        QVERIFY(Health::damage(folder.path()).isEmpty());
        write(folder.filePath(u"uuid/devinfo/2/error_stats"_s), "write_errs 2\nread_errs 0\nflush_errs 0\ncorruption_errs 3\ngeneration_errs 0\n");
        QCOMPARE(first(Health::damage(folder.path()))[u"value"_s].toInt(), 5);
    }
    void services()
    {
        const QByteArray json = R"([{"unit":"bluetooth.service","load":"loaded","active":"failed","sub":"failed","description":"Bluetooth service"},
            {"unit":"app-steam@1.service","description":"Steam"},{"unit":"home.mount","description":"/home"}])";
        QCOMPARE(Health::services(json, true).size(), 1);
        QCOMPARE(Health::services(json, false).size(), 2);
        QCOMPARE(first(Health::services(json, false))[u"name"_s], u"Bluetooth service"_s);
        QVERIFY(Health::services("[]", false).isEmpty() && Health::services("nothing", false).isEmpty());
    }
    void crashes()
    {
        QJsonArray found;
        const auto add = [&](const QString &exe, int uid) { found << QJsonObject { { u"uid"_s, uid }, { u"exe"_s, exe } }; };
        for (const QString &exe : { u"/nix/store/x/bin/.discord-wrapped"_s, u"/nix/store/y/bin/.discord-wrapped"_s, u"/nix/store/y/bin/discord"_s, u"/bin/game"_s, u"/bin/game"_s })
            add(exe, 1000);
        for (int i = 0; i < 3; ++i)
            add(u"/bin/root"_s, 0);
        const QByteArray json = QJsonDocument(found).toJson();
        const QVariantList list = Health::crashes(json, 1000);
        QCOMPARE(list.size(), 1);
        QCOMPARE(first(list)[u"name"_s], u"discord"_s);
        QCOMPARE(first(list)[u"value"_s].toInt(), 3);
    }
    void battery()
    {
        QTemporaryDir folder;
        QVERIFY(Health::battery(folder.path()).isEmpty());
        write(folder.filePath(u"BAT0/charge_full"_s), "5000000\n");
        write(folder.filePath(u"BAT0/charge_full_design"_s), "10000000\n");
        QCOMPARE(first(Health::battery(folder.path()))[u"value"_s].toInt(), 50);
        QCOMPARE(first(Health::battery(folder.path()))[u"state"_s], u"note"_s);
    }
};

QTEST_GUILESS_MAIN(TestHealth)
#include "health.moc"
