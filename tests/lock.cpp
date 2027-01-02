#include "../src/store.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <csignal>

#include <sys/file.h>

using namespace Qt::StringLiterals;

// Two applications of the family are two processes. The other one is this program, started with the name of a package to add.
static Setup setup()
{
    const QString folder = qEnvironmentVariable("TEST_FLAKE");
    Setup setup;
    setup.flake = folder;
    setup.host = u"pc"_s;
    setup.file = folder + u"/nihility-center.json"_s;
    return setup;
}

class LockTest : public QObject {
    Q_OBJECT

    QTemporaryDir m_folder;

    QString path(const QString &name) const { return m_folder.filePath(name); }
    void write(const QString &name, const QByteArray &text, bool program = false)
    {
        QFile file(path(name));
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(text) == text.size());
        if (program)
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    QStringList list() const
    {
        QFile file(path(u"flake/nihility-center.json"_s));
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll())["nixpkgs"_L1].toVariant().toStringList() : QStringList();
    }
    // Waits until the other one builds, its list is written then.
    void startOther(QProcess &other)
    {
        other.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        other.start(QCoreApplication::applicationFilePath(), { u"add"_s, u"htop"_s });
        QTRY_VERIFY(list().contains(u"htop"_s));
        QTRY_VERIFY(QFile::exists(path(u"building"_s)));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(QDir(m_folder.path()).mkpath(u"flake"_s) && QDir(m_folder.path()).mkpath(u"bin"_s));
        // A build lasts as long as the file "wait" is there.
        write(u"bin/nix"_s, "#!/bin/sh\ntouch \"$TEST_FOLDER/building\"\nwhile [ -e \"$TEST_FOLDER/wait\" ]; do sleep 0.05; done\n[ ! -e \"$TEST_FOLDER/broken\" ] || exit 1\necho \"${TEST_SYSTEM:-/nix/store/fake}\"\n", true);
        write(u"bin/pkexec"_s, "#!/bin/sh\n[ ! -e \"$TEST_FOLDER/silent\" ] || exec sleep 30\necho 'nihility-center-activate: start'\nwhile [ -e \"$TEST_FOLDER/hang\" ]; do touch \"$TEST_FOLDER/installing\"; sleep 0.05; done\n", true);
        write(u"bin/nihilityos-shell"_s, "#!/bin/sh\nsed -i \"s/shell = .*/shell = \\\"$1\\\";/\" \"$2/vars.nix\"\n", true);
        qputenv("TEST_FOLDER", m_folder.path().toLocal8Bit());
        qputenv("NIHILITY_CENTER_PROFILE", path(u"profile"_s).toLocal8Bit());
        qputenv("NIHILITY_CENTER_RUN", m_folder.path().toLocal8Bit());
        qputenv("TEST_FLAKE", path(u"flake"_s).toLocal8Bit());
        qputenv("XDG_STATE_HOME", path(u"state"_s).toLocal8Bit());
        qputenv("PATH", path(u"bin"_s).toLocal8Bit() + ':' + qgetenv("PATH"));
    }
    void init()
    {
        write(u"flake/nihility-center.json"_s, R"({ "nixpkgs": ["vlc"], "flathub": [] })");
        write(u"wait"_s, {});
        QFile::remove(path(u"building"_s));
    }

    // The second one starts and tries a change during the build of the first: nothing moves, and nothing is lost after.
    void waits()
    {
        QProcess other;
        startOther(other);
        Store store(setup());
        QSignalSpy elsewhere(&store, &Store::elsewhere);
        store.recover();
        QVERIFY(list().contains(u"htop"_s)); // not taken for a crash
        store.toggle(u"nix:gimp"_s);
        store.apply();
        QCOMPARE(store.problem(), u"elsewhere"_s);
        QCOMPARE(store.pendingCount(), 1);
        QVERIFY(store.occupied());
        QVERIFY(!store.hold());
        QVERIFY(!store.setExtra(u"appimages"_s, { u"x"_s }));
        store.acknowledge();
        store.rebuild();
        QCOMPARE(store.state(), u"idle"_s); // a change waits: refused as always
        QCOMPARE(list(), QStringList({ u"htop"_s, u"vlc"_s }));

        QFile::remove(path(u"wait"_s));
        QVERIFY(other.waitForFinished());
        QCOMPARE(other.exitCode(), 0);
        QTRY_VERIFY(!elsewhere.isEmpty());
        store.apply();
        QTRY_COMPARE(store.state(), u"done"_s);
        QCOMPARE(list(), QStringList({ u"gimp"_s, u"htop"_s, u"vlc"_s }));
    }

    // The first one is killed during its build: its half change goes away before the next one.
    void crash()
    {
        Store store(setup());
        store.recover();
        QProcess other;
        startOther(other);
        ::kill(other.processId(), SIGKILL);
        other.waitForFinished();
        QFile::remove(path(u"wait"_s));
        QVERIFY(list().contains(u"htop"_s));
        store.toggle(u"nix:gimp"_s);
        store.apply();
        QTRY_COMPARE(store.state(), u"done"_s);
        QCOMPARE(list(), QStringList({ u"gimp"_s, u"vlc"_s }));
    }

    // Killed during the installation: the list follows the system that is there.
    void crashAtTheEnd()
    {
        const QStringList kept = QDir(u"/nix/store"_s).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        if (kept.isEmpty())
            QSKIP("needs a Nix store");
        const QString system = u"/nix/store/"_s + kept.first();
        qputenv("TEST_SYSTEM", system.toLocal8Bit());
        for (const bool started : { true, false }) {
            write(u"flake/nihility-center.json"_s, R"({ "nixpkgs": ["vlc"], "flathub": [] })");
            write(u"hang"_s, {});
            QFile::remove(path(u"wait"_s));
            QFile::remove(path(u"installing"_s));
            QProcess other;
            other.setProcessChannelMode(QProcess::ForwardedErrorChannel);
            other.start(QCoreApplication::applicationFilePath(), { u"add"_s, u"htop"_s });
            QTRY_VERIFY(QFile::exists(path(u"installing"_s)));
            ::kill(other.processId(), SIGKILL);
            other.waitForFinished();
            QFile::remove(path(u"hang"_s));
            QFile::remove(path(u"profile"_s));
            QVERIFY(QFile::link(started ? system : path(u"flake"_s), path(u"profile"_s)));
            Store store(setup());
            store.recover();
            QCOMPARE(list(), started ? QStringList({ u"htop"_s, u"vlc"_s }) : QStringList({ u"vlc"_s }));
        }
    }

    // The password window went away without an answer: a cancel puts everything back, and the next try works.
    void cancelsThePassword()
    {
        QFile::remove(path(u"wait"_s));
        write(u"silent"_s, {});
        Store store(setup());
        store.recover();
        store.toggle(u"nix:gimp"_s);
        store.apply();
        QTRY_COMPARE(store.state(), u"activating"_s);
        QVERIFY(store.asking());
        store.cancel();
        QTRY_COMPARE(store.state(), u"idle"_s);
        QVERIFY(!store.asking());
        QCOMPARE(list(), QStringList({ u"vlc"_s }));
        QCOMPARE(store.pendingCount(), 1);

        QFile::remove(path(u"silent"_s));
        write(u"hang"_s, {});
        store.apply();
        QTRY_VERIFY(store.state() == "activating"_L1 && !store.asking());
        store.cancel(); // too late
        QCOMPARE(store.state(), u"activating"_s);
        QFile::remove(path(u"hang"_s));
        QTRY_COMPARE(store.state(), u"done"_s);
        QCOMPARE(list(), QStringList({ u"gimp"_s, u"vlc"_s }));
    }

    // The helper goes on after a crash: nothing moves before its end.
    void waitsForTheHelper()
    {
        QProcess other;
        startOther(other);
        ::kill(other.processId(), SIGKILL);
        other.waitForFinished();
        QFile::remove(path(u"wait"_s));
        QFile lock(path(u"nihility-center-activate.lock"_s));
        QVERIFY(lock.open(QIODevice::WriteOnly) && ::flock(lock.handle(), LOCK_EX) == 0);
        Store store(setup());
        store.recover();
        QVERIFY(list().contains(u"htop"_s));
        QVERIFY(store.occupied());
        QVERIFY(!store.setExtra(u"appimages"_s, { u"x"_s }));
        store.toggle(u"nix:gimp"_s);
        store.apply();
        QCOMPARE(store.problem(), u"elsewhere"_s);
        lock.close();
        QTRY_COMPARE(list(), QStringList({ u"vlc"_s }));
    }

    // Changed by hand after a crash: the file of the user stays.
    void edited()
    {
        QProcess other;
        startOther(other);
        ::kill(other.processId(), SIGKILL);
        other.waitForFinished();
        QFile::remove(path(u"wait"_s));
        write(u"flake/nihility-center.json"_s, R"({ "nixpkgs": ["mine"], "flathub": [] })");
        Store store(setup());
        store.recover();
        QCOMPARE(list(), QStringList({ u"mine"_s }));
    }

    // From DMS to Noctalia: a system that cannot be built puts the choice back.
    void shell()
    {
        QFile::remove(path(u"wait"_s));
        Store store(setup());
        store.recover();
        QCOMPARE(store.shell(), QString()); // not NihilityOS
        store.changeShell(u"noctalia"_s);
        QCOMPARE(store.state(), u"idle"_s);

        write(u"flake/vars.nix"_s, "{\n  # shell = \"none\";\n  shell = \"dms\";\n}\n");
        QCOMPARE(store.shell(), u"dms"_s);
        store.changeShell(u"none"_s);
        QCOMPARE(store.state(), u"idle"_s);

        write(u"broken"_s, {});
        store.changeShell(u"noctalia"_s);
        QTRY_COMPARE(store.state(), u"failed"_s);
        QCOMPARE(store.problem(), u"build"_s);
        QCOMPARE(store.shell(), u"dms"_s);
        QFile::remove(path(u"broken"_s));
        store.acknowledge();

        store.changeShell(u"noctalia"_s);
        QTRY_COMPARE(store.state(), u"done"_s);
        QCOMPARE(store.task(), u"shell"_s);
        QCOMPARE(store.shell(), u"noctalia"_s);
        store.acknowledge();

        // Cut during the build: the next start puts the choice back.
        write(u"wait"_s, {});
        QProcess other;
        other.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        QFile::remove(path(u"building"_s));
        other.start(QCoreApplication::applicationFilePath(), { u"shell"_s, u"dms"_s });
        QTRY_VERIFY(QFile::exists(path(u"building"_s)));
        QCOMPARE(store.shell(), u"dms"_s);
        ::kill(other.processId(), SIGKILL);
        other.waitForFinished();
        QFile::remove(path(u"wait"_s));
        Store next(setup());
        next.recover();
        QCOMPARE(next.shell(), u"noctalia"_s);
    }

    // The size of Steam: a system that cannot be built puts it back, and nothing else of the file moves.
    void steamSize()
    {
        QFile::remove(path(u"wait"_s));
        Store store(setup());
        store.recover();
        const QByteArray path0 = qgetenv("PATH");
        write(u"steam"_s, "#!/bin/sh\n", true);
        qputenv("PATH", m_folder.path().toLocal8Bit() + ':' + path0);
        const auto text = [this] { QFile file(path(u"flake/vars.nix"_s)); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(); };
        write(u"flake/vars.nix"_s, "{\n  shell = \"dms\";\n}\n");
        QCOMPARE(store.steamSize(), QString());
        write(u"flake/vars.nix"_s, "{\n  # steamScale = \"3\";\n  steamScale = \"1\"; # mine\n  shell = \"dms\";\n}\n");
        QCOMPARE(store.steamSize(), u"auto"_s);
        store.changeSteamSize(u"2\"; x = \""_s);
        QCOMPARE(store.state(), u"idle"_s);

        write(u"broken"_s, {});
        store.changeSteamSize(u"1.5"_s);
        QTRY_COMPARE(store.state(), u"failed"_s);
        QVERIFY(text().contains("steamScale = \"1\"; # mine"));
        QFile::remove(path(u"broken"_s));
        store.acknowledge();

        store.changeSteamSize(u"1.5"_s);
        QTRY_COMPARE(store.state(), u"done"_s);
        QCOMPARE(text(), "{\n  # steamScale = \"3\";\n  steamScale = \"1.5\"; # mine\n  shell = \"dms\";\n}\n");
        QCOMPARE(store.steamSize(), u"1.5"_s);
        store.acknowledge();
        store.changeSteamSize(u"auto"_s);
        QTRY_COMPARE(store.state(), u"done"_s);
        QVERIFY(text().contains("steamScale = \"\"; # mine"));
        store.acknowledge();
        qputenv("PATH", path0);
    }

    // A backup copies the configuration: nobody changes it meanwhile, not even its own application.
    void copy()
    {
        QFile::remove(path(u"wait"_s));
        Store store(setup());
        store.recover();
        QVERIFY(store.hold());
        store.toggle(u"nix:gimp"_s);
        store.apply();
        QCOMPARE(store.problem(), u"elsewhere"_s);
        store.letGo();
        store.acknowledge();
        store.apply();
        QTRY_COMPARE(store.state(), u"done"_s);
    }

    // The system of a backup runs, but its files cannot be copied: no other change before they are.
    void unfinishedRestore()
    {
        QFile::remove(path(u"wait"_s));
        write(u"backup"_s, "#!/bin/sh\n[ -e \"$TEST_FOLDER/room\" ]\n", true);
        qputenv("NIHILITY_CENTER_BACKUP", path(u"backup"_s).toLocal8Bit());
        QVERIFY(QDir(m_folder.path()).mkpath(u"restore"_s));
        write(u"restore/flake.nix"_s, "{}");
        write(u"system"_s, {});
        QFile::remove(path(u"profile"_s));
        QVERIFY(QFile::link(path(u"system"_s), path(u"profile"_s)));
        const QString system = QFileInfo(path(u"profile"_s)).canonicalFilePath();
        write(u"state/nihility-center/unfinished.json"_s, QJsonDocument(QJsonObject { { u"source"_s, path(u"restore"_s) }, { u"system"_s, system } }).toJson());

        Store store(setup());
        store.recover();
        store.toggle(u"nix:gimp"_s);
        store.apply();
        QCOMPARE(store.problem(), u"half"_s);
        QVERIFY(store.restoring());
        QCOMPARE(list(), QStringList({ u"vlc"_s }));
        store.acknowledge();

        write(u"room"_s, {});
        store.apply();
        QTRY_COMPARE(store.state(), u"done"_s);
        QVERIFY(!store.restoring());
        qunsetenv("NIHILITY_CENTER_BACKUP");
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(u"nihility-center"_s);
    if (argc == 3 && qstrcmp(argv[1], "shell") == 0) {
        Store store(setup());
        store.recover();
        store.changeShell(QString::fromLocal8Bit(argv[2]));
        return app.exec();
    }
    if (argc == 3 && qstrcmp(argv[1], "add") == 0) {
        Store store(setup());
        store.recover();
        store.toggle(u"nix:"_s + QString::fromLocal8Bit(argv[2]));
        QObject::connect(&store, &Store::stateChanged, &app, [&] {
            if (!store.busy())
                QMetaObject::invokeMethod(&app, [&] { app.exit(store.state() == "done"_L1 ? 0 : 1); }, Qt::QueuedConnection);
        });
        store.apply();
        return app.exec();
    }
    LockTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "lock.moc"
