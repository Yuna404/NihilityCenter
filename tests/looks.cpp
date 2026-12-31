#include "../src/looks.h"

#include "../src/configtext.h"

#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace Qt::StringLiterals;

class TestLooks : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;
    static QByteArray text(const QJsonObject &object) { return QJsonDocument(object).toJson(); }

private slots:
    void initTestCase()
    {
        qputenv("XDG_DATA_HOME", m_home.filePath(u"data"_s).toUtf8());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(u"config"_s).toUtf8());
    }

    void onlyKnownValues()
    {
        const QJsonObject look = Looks::clean({ { u"name"_s, u"Nuit\n rouge"_s }, { u"shell"_s, u"dms; rm"_s }, { u"compositor"_s, u"Niri"_s }, { u"hooks"_s, u"rm -rf ~"_s }, { u"_walls"_s, QJsonObject { { u"*"_s, u"/etc/passwd"_s } } },
            { u"dots"_s, QJsonArray { u"#ff0000"_s, u"url(x)"_s } },
            { u"icons"_s, QJsonObject { { u"theme"_s, u"../../x"_s } } },
            { u"colors"_s, QJsonObject { { u"source"_s, u"custom"_s }, { u"name"_s, u"../a"_s }, { u"_file"_s, u"/etc/passwd"_s }, { u"tuning"_s, QJsonObject { { u"matugenScheme"_s, u"scheme-content"_s }, { u"customThemeFile"_s, u"x"_s }, { u"matugenSeedColor"_s, u""_s } } },
                             { u"palette"_s, QJsonObject { { u"dark"_s, QJsonObject { { u"primary"_s, u"#ff4769"_s }, { u"run"_s, u"$(reboot)"_s }, { u"file"_s, u"/home/a"_s } } } } } } },
            { u"settings"_s, QJsonObject { { u"gap"_s, 12 }, { u"blurOn"_s, true }, { u"cursorTheme"_s, u"Bibata-Modern"_s }, { u"animIn"_s, u"a\"\nspawn"_s }, { u"a.b"_s, 1 }, { u"list"_s, QJsonArray { 1 } } } } });
        QCOMPARE(look["name"_L1].toString(), u"Nuit rouge"_s);
        QVERIFY(!look.contains("shell"_L1) && !look.contains("hooks"_L1) && !look.contains("_walls"_L1) && !look.contains("icons"_L1));
        QCOMPARE(look["dots"_L1].toArray().size(), 1);
        const QJsonObject colors = look["colors"_L1].toObject();
        QVERIFY(!colors.contains("name"_L1) && !colors.contains("_file"_L1));
        QCOMPARE(colors["palette"_L1]["dark"_L1].toObject(), (QJsonObject { { u"primary"_s, u"#ff4769"_s } }));
        QCOMPARE(colors["tuning"_L1].toObject(), (QJsonObject { { u"matugenScheme"_s, u"scheme-content"_s }, { u"matugenSeedColor"_s, u""_s } }));
        QCOMPARE(look["settings"_L1].toObject(), (QJsonObject { { u"gap"_s, 12 }, { u"blurOn"_s, true }, { u"cursorTheme"_s, u"Bibata-Modern"_s } }));
        QCOMPARE(Looks::clean(look), look);
        QCOMPARE(Looks::clean({ { u"colors"_s, QJsonObject { { u"source"_s, u"builtin"_s }, { u"name"_s, u"Rosé Pine"_s } } } })["colors"_L1]["name"_L1].toString(), u"Rosé Pine"_s);
    }

    void sentAndReceived()
    {
        QImage image(40, 30, QImage::Format_RGB32);
        image.fill(Qt::red);
        image.setText(u"Comment"_s, u"my-secret-place"_s);
        const QString place = Looks::folder() + u"/mine-1"_s;
        QVERIFY(QDir().mkpath(place) && image.save(place + u"/wallpaper.png"_s));
        QVERIFY(ConfigText::writeText(place + u"/look.json"_s, QString::fromUtf8(text({ { u"name"_s, u"Mien"_s }, { u"settings"_s, QJsonObject { { u"gap"_s, 9 } } } }))));
        const QByteArray sent = Looks::pack(u"mine-1"_s);
        const QByteArray picture = QByteArray::fromBase64(QJsonDocument::fromJson(sent)["picture"_L1].toString().toLatin1());
        QVERIFY(!picture.isEmpty() && !picture.contains("my-secret-place"));

        QString id;
        QCOMPARE(Looks::unpack(sent, &id), QString());
        QVERIFY(QImage(Looks::folder() + u'/' + id + u"/wallpaper.jpg"_s).size() == QSize(40, 30));
        const QJsonObject look = QJsonDocument::fromJson(ConfigText::readText(Looks::folder() + u'/' + id + u"/look.json"_s).toUtf8()).object();
        QVERIFY(look["received"_L1].toBool() && look["settings"_L1]["gap"_L1].toInt() == 9);

        QCOMPARE(Looks::unpack("hello", &id), u"file"_s);
        QCOMPARE(Looks::unpack(text({ { u"format"_s, 1 }, { u"name"_s, u"x"_s }, { u"picture"_s, u"aGVsbG8="_s } }), &id), u"file"_s);
        QCOMPARE(Looks::unpack(text({ { u"format"_s, 2 }, { u"name"_s, u"x"_s } }), &id), u"newer"_s);
        QCOMPARE(QDir(Looks::folder()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 2);
    }

    // A DMS that answers like the real one: its dump leaves out what still has the value it comes with.
    void comesBackWithDms()
    {
        const QString bin = m_home.filePath(u"bin"_s);
        const QString state = m_home.filePath(u"dms"_s);
        QVERIFY(QDir().mkpath(bin) && QDir().mkpath(state));
        QVERIFY(QFile::copy(QFINDTESTDATA("fake-dms.sh"), bin + u"/dms"_s));
        QVERIFY(QFile::setPermissions(bin + u"/dms"_s, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("FAKE_DMS", state.toUtf8());
        qputenv("PATH", bin.toUtf8() + ':' + qgetenv("PATH"));

        QString id;
        QCOMPARE(Looks::unpack(text({ { u"format"_s, 1 }, { u"name"_s, u"ami"_s }, { u"shell"_s, u"dms"_s }, { u"colors"_s, QJsonObject { { u"source"_s, u"builtin"_s }, { u"name"_s, u"green"_s }, { u"tuning"_s, QJsonObject { { u"matugenScheme"_s, u"scheme-rainbow"_s } } } } } }), &id), QString());
        Looks looks(u"dms"_s, { u"Niri"_s, [] { return QVariantMap(); }, [](const QVariantMap &, bool) { return QStringList(); } });
        const auto value = [&](const QString &key) { return ConfigText::readText(state + u"/set."_s + key).trimmed(); };
        looks.apply(id);
        QTRY_COMPARE_WITH_TIMEOUT(looks.busy(), QString(), 20000);
        QCOMPARE(value(u"currentThemeName"_s), u"green"_s);
        QCOMPARE(value(u"matugenScheme"_s), u"scheme-rainbow"_s);
        looks.goBack();
        QTRY_COMPARE_WITH_TIMEOUT(looks.busy(), QString(), 20000);
        QCOMPARE(value(u"currentThemeName"_s), u"purple"_s);
        QCOMPARE(value(u"matugenScheme"_s), u"scheme-tonal-spot"_s);
        QCOMPARE(value(u"iconThemeDark"_s), u"System Default"_s);
        QCOMPARE(looks.missed(), QStringList());
    }

    void names()
    {
        QCOMPARE(Looks::fileName(u"Nuit / d'été"_s), u"Nuit  dété.nihility-look"_s);
        QCOMPARE(Looks::fileName(u"../"_s), u"look.nihility-look"_s);
    }
};

QTEST_GUILESS_MAIN(TestLooks)
#include "looks.moc"
