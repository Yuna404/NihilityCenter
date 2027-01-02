// Applications in one file: installed, replaced, removed, and nothing is lost when a step fails.
#include "../src/appimages.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestAppImages : public QObject {
    Q_OBJECT
    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<Store> m_store;
    std::unique_ptr<AppImages> m_apps;

    QString at(const QString &path) const { return m_home->filePath(path); }
    QString menu(const QString &id) const { return at(u"data/applications/nihility-center-"_s + id + u".desktop"_s); }
    QString home(const QString &id) const { return AppImages::folder() + u'/' + id; }
    static QString read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }
    void write(const QString &path, const QByteArray &content)
    {
        QVERIFY(QDir().mkpath(QFileInfo(path).path()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
    }
    // The beginning of a real one, then its menu entry for the false "appimage-run".
    QUrl appImage(const QString &name, const QByteArray &entry, char machine = QSysInfo::currentCpuArchitecture() == "arm64"_L1 ? '\xb7' : '\x3e')
    {
        QByteArray head = QByteArray("\x7f" "ELF\x02\x01\x01\x00" "AI\x02", 11).leftJustified(32, '\0');
        head[18] = machine;
        write(at(name), head + entry);
        return QUrl::fromLocalFile(at(name));
    }
    QStringList hidden() const { return QDir(AppImages::folder()).entryList({ u".*"_s }, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot); }
    QJsonArray list() const { return QJsonDocument::fromJson(read(at(u"flake/nihility-center.json"_s)).toUtf8())["appimages"_L1].toArray(); }

private slots:
    void init()
    {
        m_home = std::make_unique<QTemporaryDir>();
        for (const auto &[name, folder] : { std::pair("HOME", ""), std::pair("XDG_DATA_HOME", "data"), std::pair("XDG_STATE_HOME", "state"), std::pair("XDG_CACHE_HOME", "cache"), std::pair("NIHILITY_CENTER_STATE", "center") })
            qputenv(name, QFile::encodeName(at(QString::fromLatin1(folder))));
        write(at(u"bin/appimage-run"_s), "#!/bin/sh\n[ \"$1\" = -x ] || exit 2\ngrep -q BROKEN \"$3\" && exit 1\nmkdir -p \"$2\"\ntouch \"$2/AppRun\"\ntail -c +33 \"$3\" > \"$2/tool.desktop\"\necho picture > \"$2/tool.png\"\n");
        QFile(at(u"bin/appimage-run"_s)).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        static const QByteArray path = qgetenv("PATH");
        qputenv("PATH", QFile::encodeName(at(u"bin"_s)) + ':' + path);
        write(at(u"flake/nihility-center.json"_s), "{}");
        write(at(u"data/applications/other.desktop"_s), "[Desktop Entry]\n");
        Setup setup;
        setup.flake = at(u"flake"_s);
        setup.host = u"pc"_s;
        setup.file = at(u"flake/nihility-center.json"_s);
        m_store = std::make_unique<Store>(setup);
        m_apps = std::make_unique<AppImages>(m_store.get());
        m_apps->start();
    }
    void cleanup()
    {
        m_apps.reset();
        m_store.reset();
    }

    void installs()
    {
        const QUrl file = appImage(u"My Tool-1.2-x86_64.AppImage"_s, "[Desktop Entry]\nName=My Tool\nName[fr]=Mon outil\nExec=env -u LD_PRELOAD DARK=1 AppRun --new %U\nIcon=tool\nCategories=Utility;\nX-AppImage-Version=1.2\nActions=evil;\n");
        m_apps->addFile(file);
        QTRY_COMPARE(m_apps->state(), u"done"_s);
        QCOMPARE(m_apps->items().size(), 1);
        QCOMPARE(m_apps->items()[0].toMap()[u"version"_s].toString(), u"1.2"_s);
        const QString entry = read(menu(u"my-tool"_s));
        QVERIFY(entry.contains(u"\nName[fr]=Mon outil\n"_s));
        QVERIFY2(entry.contains(u"DARK=1 appimage-run -w \""_s + home(u"my-tool"_s) + u"/app\" -- --new %U\n"_s), qPrintable(entry));
        QVERIFY(entry.contains(u"\nIcon="_s + home(u"my-tool"_s) + u"/icon.png\n"_s));
        QVERIFY(!entry.contains(u"Actions"_s));
        QVERIFY(QFileInfo::exists(file.toLocalFile())); // the file of the person stays
        QCOMPARE(list()[0]["id"_L1].toString(), u"my-tool"_s);
        QCOMPARE(hidden(), QStringList());

        write(at(u"bin/appimage-run"_s), "#!/bin/sh\necho \"$DARK $*\" > \"$HOME/opened\"\n");
        QVERIFY(m_apps->open(u"my-tool"_s) && !m_apps->open(u"../other"_s));
        QTRY_COMPARE(read(at(u"opened"_s)), u"1 -w "_s + home(u"my-tool"_s) + u"/app -- --new\n"_s);

        m_apps->remove(u"my-tool"_s);
        QVERIFY(!QFileInfo::exists(home(u"my-tool"_s)) && !QFileInfo::exists(menu(u"my-tool"_s)));
        QVERIFY(QFileInfo::exists(at(u"data/applications/other.desktop"_s)));
        QCOMPARE(list().size(), 0);
    }

    void refuses_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<QString>("problem");
        QTest::newRow("a page") << QByteArray("<!doctype html><html></html>") << u"not-appimage"_s;
        QTest::newRow("empty") << QByteArray() << u"not-appimage"_s;
        QTest::newRow("broken") << QByteArray("BROKEN") << u"unpack"_s;
        QTest::newRow("another processor") << QByteArray("ARM") << u"processor"_s;
    }
    void refuses()
    {
        QFETCH(QByteArray, content);
        QFETCH(QString, problem);
        const QString name = u"a.AppImage"_s;
        if (content == "BROKEN" || content == "ARM")
            appImage(name, content, content == "ARM" ? '\x28' : QSysInfo::currentCpuArchitecture() == "arm64"_L1 ? '\xb7' : '\x3e');
        else
            write(at(name), content);
        m_apps->addFile(QUrl::fromLocalFile(at(name)));
        QTRY_COMPARE(m_apps->state(), u"failed"_s);
        QCOMPARE(m_apps->problem(), problem);
        QCOMPARE(hidden(), QStringList());
        QCOMPARE(m_apps->items().size(), 0);
    }

    // A new version takes the place of the old one, which comes back when the new one cannot be finished.
    void replaces()
    {
        m_apps->addFile(appImage(u"a.AppImage"_s, "[Desktop Entry]\nName=Tool\nX-AppImage-Version=1\n"));
        QTRY_COMPARE(m_apps->state(), u"done"_s);
        m_apps->addFile(appImage(u"a.AppImage"_s, "[Desktop Entry]\nName=Tool\nX-AppImage-Version=2\n"));
        QTRY_COMPARE(m_apps->state(), u"done"_s);
        QCOMPARE(m_apps->items().size(), 1);
        QCOMPARE(m_apps->items()[0].toMap()[u"version"_s].toString(), u"2"_s);

        QVERIFY(QFile::remove(menu(u"tool"_s)) && QDir().mkpath(menu(u"tool"_s))); // cannot be written
        m_apps->addFile(appImage(u"a.AppImage"_s, "[Desktop Entry]\nName=Tool\nX-AppImage-Version=3\n"));
        QTRY_COMPARE(m_apps->state(), u"failed"_s);
        QCOMPARE(m_apps->items().size(), 1);
        QCOMPARE(m_apps->items()[0].toMap()[u"version"_s].toString(), u"2"_s);
        QCOMPARE(hidden(), QStringList());
    }

    // The names come from a file that somebody else wrote.
    void strange()
    {
        write(at(u"data/nihility-center/keep"_s), "x");
        m_apps->addFile(appImage(u"a.AppImage"_s, "[Desktop Entry]\nName=../../Été $HOME\nIcon=../../../keep\nExec=\n"));
        QTRY_COMPARE(m_apps->state(), u"done"_s);
        QCOMPARE(m_apps->items()[0].toMap()[u"id"_s].toString(), u"ete-home"_s);
        QVERIFY(!read(menu(u"ete-home"_s)).contains(u"Icon="_s));
        for (const QString &id : { u".."_s, u"../.."_s, u""_s, u"a/../.."_s })
            m_apps->remove(id);
        QVERIFY(QFileInfo::exists(at(u"data/nihility-center/keep"_s)) && QFileInfo::exists(home(u"ete-home"_s)));
        m_apps->addFile(appImage(u"工具.AppImage"_s, "[Desktop Entry]\nName=工具\n"));
        QTRY_COMPARE(m_apps->state(), u"done"_s);
        QCOMPARE(m_apps->items().size(), 2);
    }

    // What an interrupted installation left, but not the one that another application is doing.
    void cleans()
    {
        write(AppImages::folder() + u"/.new-999999999-abc/download"_s, "x");
        const QString mine = u"/.new-%1-abc"_s.arg(QCoreApplication::applicationPid());
        write(AppImages::folder() + mine + u"/download"_s, "x");
        m_apps->start();
        QCOMPARE(hidden(), QStringList({ mine.mid(1) }));
    }

    // Only what can be checked: a secure address and a hash.
    void shared()
    {
        const QString hash = QString(64, u'a');
        const auto entry = [](const QString &id, const QString &file, const QString &sum) { return QVariantMap { { u"id"_s, id }, { u"file"_s, file }, { u"sha256"_s, sum } }; };
        m_apps->add({ entry(u"a"_s, u"http://127.0.0.1/a"_s, hash), entry(u"../b"_s, u"https://127.0.0.1/a"_s, hash), entry(u"c"_s, u"https://127.0.0.1/a"_s, u"abc"_s) });
        QCOMPARE(list().size(), 0);
        QCOMPARE(m_apps->state(), u"idle"_s);
        m_apps->addLink(u"http://example.org/a.AppImage"_s);
        QCOMPARE(m_apps->problem(), u"not-secure"_s);
        QCOMPARE(hidden(), QStringList());
    }
};

QTEST_GUILESS_MAIN(TestAppImages)
#include "appimages.moc"
