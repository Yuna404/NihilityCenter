#include "../src/gaming.h"
#include "../src/markdown.h"
#include "../src/protons.h"
#include "../src/shaders.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

void write(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

QJsonObject asset(const QString &base, const QString &name, qint64 size = 1, const QString &digest = {})
{
    return { { u"name"_s, name }, { u"size"_s, size }, { u"browser_download_url"_s, base + name }, { u"digest"_s, digest } };
}

// The files of a folder, for a program that asks for them by http.
class Server : public QTcpServer {
public:
    QMap<QString, QByteArray> files;
    Server()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                const QString path = QString::fromUtf8(socket->readAll().split(' ').value(1));
                const QByteArray body = files.value(path);
                socket->write(files.contains(path) ? "HTTP/1.1 200 OK\r\n" : "HTTP/1.1 404 No\r\n");
                socket->write("Connection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
    }
    QString address(const QString &path) const { return u"http://127.0.0.1:%1%2"_s.arg(serverPort()).arg(path); }
};

} // namespace

class TestGaming : public QObject {
    Q_OBJECT

    QTemporaryDir m_home;
    QString m_tools;

private slots:
    void notes()
    {
        QCOMPARE(plainMarkdown(u"## New\r\n![a](https://x/y.png)- **one** [two](https://x)\n<!-- no\nno --><img\n src='https://x/y.png'>1 < 2"_s), u"#### New\n- **one** two\n1 < 2"_s);
        QCOMPARE(plainMarkdown(u"```\n# kept\n```"_s), u"```\n# kept\n```"_s);
        // What would show a picture of another server.
        for (const auto text : { "<<b>img src=x>", "!![a](b)[c](https://x)", "![a][b]\n\n[b]: https://x", "!<b></b>[a](https://x)", "<i<b>mg src=x>" }) {
            const QString plain = plainMarkdown(QString::fromUtf8(text));
            QVERIFY2(!plain.contains("!["_L1) && !plain.contains(QRegularExpression(u"<[a-z]"_s)), qPrintable(plain));
        }
    }
    void initTestCase()
    {
        qputenv("HOME", m_home.path().toUtf8());
        for (const char *name : { "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_CONFIG_HOME" })
            qunsetenv(name);
        QVERIFY(Protons::steamFolder().isEmpty());
        QDir().mkpath(m_home.filePath(u".local/share/Steam/steamapps"_s));
        m_tools = QFileInfo(m_home.filePath(u".local/share/Steam"_s)).canonicalFilePath() + u"/compatibilitytools.d"_s;
        QCOMPARE(Protons::toolsFolder(), m_tools);
    }

    // The names are the real ones, seen on 2026-12-31.
    void versions()
    {
        Protons::Family family;
        family.downloads = u"https://github.com/a/b/releases/download/"_s;
        family.strip = QRegularExpression(u"^cachyos-|-slr$|-nightly$"_s);
        const QString base = family.downloads + u"t/"_s;
        const QJsonArray answer {
            QJsonObject { { u"tag_name"_s, u"cachyos-11.0-20261015-slr"_s }, { u"published_at"_s, u"2026-10-20T21:21:40Z"_s }, { u"name"_s, u"Version"_s },
                { u"assets"_s, QJsonArray { asset(base, u"proton-cachyos-11.0-20261015-slr-arm64.tar.xz"_s), asset(base, u"proton-cachyos-11.0-20261015-slr-x86_64.sha512sum"_s), asset(base, u"proton-cachyos-11.0-20261015-slr-x86_64.tar.xz"_s, 5, u"sha256:ab"_s),
                                            asset(base, u"proton-cachyos-11.0-20261015-slr-x86_64_v3.tar.xz"_s), asset(u"https://evil.example/"_s, u"proton-x86_64_wow64.tar.xz"_s) } } },
            QJsonObject { { u"tag_name"_s, u"cachyos-11.0-20261221-nightly"_s }, { u"published_at"_s, u"2026-12-21T00:00:00Z"_s }, { u"prerelease"_s, true }, { u"name"_s, u"GE-Proton11-18 Released - bugged, do not use."_s },
                { u"assets"_s, QJsonArray { asset(base, u"proton-cachyos-native-x86_64.tar.xz"_s), asset(base, u"proton-rtsp-11.0-20260609-4.tar.gz"_s), asset(base, u"proton-rtsp-11.0-20260609-4.tar.gz.sha512sum"_s) } } },
            QJsonObject { { u"tag_name"_s, u"nothing"_s }, { u"assets"_s, QJsonArray {} } },
        };
        const QVariantList list = Protons::read(family, QJsonDocument(answer).toJson());
        QCOMPARE(list.size(), 2);
        const QVariantMap night = list[0].toMap();
        QCOMPARE(night[u"name"_s].toString(), u"11.0-20261221"_s);
        QVERIFY(night[u"preview"_s].toBool() && night[u"warned"_s].toBool());
        QCOMPARE(night[u"builds"_s].toList().size(), 1);
        QCOMPARE(night[u"builds"_s].toList()[0].toMap()[u"sum"_s].toString(), base + u"proton-rtsp-11.0-20260609-4.tar.gz.sha512sum"_s);
        const QVariantList builds = list[1].toMap()[u"builds"_s].toList();
        QCOMPARE(builds.size(), 2);
        QCOMPARE(builds[0].toMap()[u"digest"_s].toString(), u"ab"_s);
        QVERIFY(!builds[0].toMap()[u"sum"_s].toString().isEmpty());
        QCOMPARE(builds[1].toMap()[u"build"_s].toString(), u"v3"_s);
        QVERIFY(!list[1].toMap()[u"warned"_s].toBool());
        QCOMPARE(Protons::read(family, "not json").size(), 0);
    }

    // Downloaded, checked, unpacked, seen, then removed. A damaged one leaves nothing.
    void installs()
    {
        const QTemporaryDir work;
        const QString name = u"proton-test-1-x86_64"_s;
        write(work.filePath(name + u"/proton"_s), "#!/bin/sh\n");
        write(work.filePath(name + u"/compatibilitytool.vdf"_s), "\"compatibilitytools\"\n{\n  \"compat_tools\"\n  {\n    \"test-one\" // name\n    {\n    }\n  }\n}\n");
        const QString file = name + u".tar.xz"_s;
        QCOMPARE(QProcess::execute(u"tar"_s, { u"-cJf"_s, work.filePath(file), u"-C"_s, work.path(), name }), 0);
        QFile archive(work.filePath(file));
        QVERIFY(archive.open(QIODevice::ReadOnly));
        const QByteArray data = archive.readAll();

        Server server;
        const QString base = server.address(u"/files/"_s);
        const auto release = [&](const QString &tag, const QJsonArray &assets) { return QJsonObject { { u"tag_name"_s, tag }, { u"published_at"_s, u"2026-01-01T00:00:00Z"_s }, { u"assets"_s, assets } }; };
        const QString good = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
        server.files[u"/files/"_s + file] = data;
        server.files[u"/files/bad-x86_64.tar.xz"_s] = data;
        server.files[u"/files/sum-x86_64.tar.xz"_s] = data;
        server.files[u"/files/sum-x86_64.sha512sum"_s] = QCryptographicHash::hash(data, QCryptographicHash::Sha512).toHex() + "  sum-x86_64.tar.xz\n";
        server.files[u"/list"_s] = QJsonDocument(QJsonArray { release(u"1"_s, { asset(base, file, data.size(), u"sha256:"_s + good) }), release(u"2"_s, { asset(base, u"bad-x86_64.tar.xz"_s, data.size(), u"sha256:00"_s) }),
                                                       release(u"3"_s, { asset(base, u"sum-x86_64.tar.xz"_s, data.size()), asset(base, u"sum-x86_64.sha512sum"_s) }) })
                                       .toJson();
        write(work.filePath(u"list.json"_s), QJsonDocument(QJsonArray { QJsonObject { { u"id"_s, u"test"_s }, { u"place"_s, u"first"_s }, { u"releases"_s, server.address(u"/list"_s) }, { u"downloads"_s, base }, { u"folder"_s, u"^proton-test-"_s } } }).toJson());

        Protons protons(nullptr, work.filePath(u"list.json"_s));
        const auto family = [&] { return protons.families()[0].toMap(); };
        const auto installed = [&](int version) { return family()[u"versions"_s].toList()[version].toMap()[u"builds"_s].toList()[0].toMap()[u"folder"_s].toString(); };
        protons.load({ u"first"_s });
        QTRY_COMPARE(family()[u"state"_s].toString(), u"ready"_s);

        protons.install(u"test"_s, u"bad-x86_64.tar.xz"_s);
        QTRY_COMPARE(protons.state(), u"failed"_s);
        QCOMPARE(protons.problem(), u"damaged"_s);
        QCOMPARE(QDir(m_tools).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList());

        protons.install(u"test"_s, file);
        QTRY_COMPARE(protons.state(), u"done"_s);
        QCOMPARE(protons.progress(), 1.0);
        QCOMPARE(installed(0), name);
        QCOMPARE(QDir(m_tools).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList { name });

        // The same folder from another file, checked with the sum of the author: it replaces the first one.
        protons.install(u"test"_s, u"sum-x86_64.tar.xz"_s);
        QTRY_COMPARE(protons.state(), u"done"_s);
        QCOMPARE(installed(0), QString());
        QCOMPARE(installed(2), name);

        protons.install(u"test"_s, file);
        protons.cancel();
        QCOMPARE(protons.state(), u"idle"_s);
        QCOMPARE(installed(2), name);

        write(m_home.filePath(u".local/share/Steam/config/config.vdf"_s), "\"CompatToolMapping\"\n{\n\"0\"\n{\n\"name\"\t\t\"test-one\"\n}\n\"730\"\n{\n\"name\"\t\t\"test-one\"\n}\n\"731\"\n{\n\"name\"\t\t\"other\"\n}\n}\n");
        QCOMPARE(protons.users(name), 1);
        protons.remove(u"../steamapps"_s);
        QVERIFY(QFileInfo::exists(m_home.filePath(u".local/share/Steam/steamapps"_s)));
        protons.remove(name);
        QCOMPARE(installed(2), QString());
        QTRY_COMPARE(QDir(m_tools).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList());
    }

    // The latest version keeps its folder and its name, and waits while a game uses it.
    void follows()
    {
        const QTemporaryDir work;
        Server server;
        const QString base = server.address(u"/files/"_s);
        QJsonArray releases;
        const auto publish = [&](const QString &version, bool warned = false) {
            QJsonArray assets;
            for (const QString &kind : { u"x86_64"_s, u"x86_64_v3"_s }) {
                const QString name = u"proton-two-%1-%2"_s.arg(version, kind);
                write(work.filePath(name + u"/proton"_s), version.toUtf8());
                write(work.filePath(name + u"/compatibilitytool.vdf"_s), "\"compatibilitytools\"\n{\n  \"compat_tools\"\n  {\n    \"" + name.toUtf8() + "\"\n    {\n      \"display_name\" \"Old\"\n    }\n  }\n}\n");
                QCOMPARE(QProcess::execute(u"tar"_s, { u"-cJf"_s, work.filePath(name + u".tar.xz"_s), u"-C"_s, work.path(), name }), 0);
                QFile archive(work.filePath(name + u".tar.xz"_s));
                QVERIFY(archive.open(QIODevice::ReadOnly));
                const QByteArray data = archive.readAll();
                server.files[u"/files/"_s + name + u".tar.xz"_s] = data;
                assets << asset(base, name + u".tar.xz"_s, data.size());
            }
            releases << QJsonObject { { u"tag_name"_s, version }, { u"name"_s, warned ? u"broken"_s : version }, { u"published_at"_s, u"2026-01-0%1T00:00:00Z"_s.arg(version) }, { u"assets"_s, assets } };
            server.files[u"/list"_s] = QJsonDocument(releases).toJson();
            QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/nihility-center/protons/two.json"_s);
        };
        write(work.filePath(u"list.json"_s), QJsonDocument(QJsonArray { QJsonObject { { u"id"_s, u"two"_s }, { u"name"_s, u"Two"_s }, { u"place"_s, u"first"_s }, { u"releases"_s, server.address(u"/list"_s) }, { u"downloads"_s, base }, { u"folder"_s, u"^proton-two-"_s } } }).toJson());
        const QString folder = m_tools + u"/proton-two-latest-v3"_s;
        const auto text = [&](const QString &name) {
            QFile file(folder + u'/' + name);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };

        const QString runners = m_home.filePath(u".local/share/twintaillauncher/compatibility/runners"_s);
        write(runners + u"/proton-two-1-x86_64/mine"_s, "");
        QVERIFY(QFile::link(m_tools + u"/gone"_s, runners + u"/gone"_s));
        publish(u"1"_s);
        Protons protons(nullptr, work.filePath(u"list.json"_s));
        const auto family = [&] { return protons.families()[0].toMap(); };
        protons.load({ u"first"_s });
        QTRY_COMPARE(family()[u"state"_s].toString(), u"ready"_s);
        protons.follow(u"two"_s, u"stable"_s, u"v3"_s);
        QTRY_COMPARE(protons.state(), u"done"_s);
        QVERIFY(!protons.renewing());
        QCOMPARE(text(u"proton"_s), "1");
        QVERIFY(text(u"compatibilitytool.vdf"_s).contains("\"proton-two-latest-v3\""));
        QVERIFY(text(u"compatibilitytool.vdf"_s).contains("\"display_name\" \"Two Latest v3\""));
        QCOMPARE(family()[u"follows"_s].toList().size(), 1);
        QCOMPARE(family()[u"own"_s].toList().size(), 0);

        // A fixed version stays where it is.
        protons.install(u"two"_s, u"proton-two-1-x86_64.tar.xz"_s);
        QTRY_COMPARE(protons.state(), u"done"_s);

        // The next start of the application, while a game runs, then without it.
        publish(u"2"_s);
        publish(u"3"_s, true);
        QProcess game;
        game.start(u"sh"_s, { u"-c"_s, u"read x"_s, folder + u"/proton"_s });
        QVERIFY(game.waitForStarted());
        Protons again(nullptr, work.filePath(u"list.json"_s));
        again.refresh();
        QTRY_COMPARE(again.families()[0].toMap()[u"state"_s].toString(), u"ready"_s);
        QTest::qWait(50);
        QCOMPARE(again.state(), u"idle"_s);
        QVERIFY(again.families()[0].toMap()[u"follows"_s].toList()[0].toMap()[u"late"_s].toBool());
        game.closeWriteChannel();
        QVERIFY(game.waitForFinished());
        again.refresh();
        QTRY_COMPARE(again.state(), u"done"_s);
        QVERIFY(again.renewing());
        QCOMPARE(text(u"proton"_s), "2");
        const QVariantMap followed = again.families()[0].toMap()[u"follows"_s].toList()[0].toMap();
        QCOMPARE(followed[u"version"_s].toString(), u"2"_s);
        QVERIFY(!followed[u"late"_s].toBool());
        QVERIFY(QFileInfo::exists(m_tools + u"/proton-two-1-x86_64/proton"_s));
        QCOMPARE(QDir(m_tools).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size(), 2);

        // TwintailLauncher has it too, but keeps its own files.
        QFile shared(runners + u"/proton-two-latest-v3/proton"_s);
        QVERIFY(shared.open(QIODevice::ReadOnly));
        QCOMPARE(shared.readAll(), "2");
        QVERIFY(!QFileInfo(runners + u"/gone"_s).isSymLink());
        again.remove(u"proton-two-latest-v3"_s);
        again.remove(u"proton-two-1-x86_64"_s);
        QCOMPARE(QDir(runners).entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot), QStringList { u"proton-two-1-x86_64"_s });
        QVERIFY(QFileInfo::exists(runners + u"/proton-two-1-x86_64/mine"_s));
    }

    void settings()
    {
        const QString text = u"# ---- Global ---- #\n[global]\n# Upscalers\nPROTON_UPSCALER_UPGRADE = 1\n\n[steam:1]\nPROTON_HUD = 3\n"_s;
        QCOMPARE(Gaming::read(text), (QVariantMap { { u"PROTON_UPSCALER_UPGRADE"_s, u"1"_s } }));
        const QString more = Gaming::edit(text, { { u"PROTON_FRAME_RATE"_s, u"60"_s }, { u"PROTON_HUD"_s, QString() } });
        QCOMPARE(more, u"# ---- Global ---- #\n[global]\n# Upscalers\nPROTON_UPSCALER_UPGRADE = 1\nPROTON_FRAME_RATE = 60\n\n[steam:1]\nPROTON_HUD = 3\n"_s);
        QCOMPARE(Gaming::edit(more, { { u"PROTON_FRAME_RATE"_s, QString() } }), text);
        QCOMPARE(Gaming::edit(QString(), { { u"A"_s, u"1"_s } }), u"[global]\nA = 1\n"_s);
        QCOMPARE(Gaming::edit(u"[steam:1]\nA = 2\n"_s, { { u"A"_s, u"1"_s } }), u"[steam:1]\nA = 2\n\n[global]\nA = 1\n"_s);

        // One game: its own part, that goes away with its last setting.
        const QString game = u"steam:730"_s;
        const QString own = Gaming::edit(text, { { u"PROTON_FRAME_RATE"_s, u"-1"_s } }, game);
        QCOMPARE(own, text + u"\n[steam:730]\nPROTON_FRAME_RATE = -1\n"_s);
        QCOMPARE(Gaming::read(own, game), (QVariantMap { { u"PROTON_FRAME_RATE"_s, u"-1"_s } }));
        QCOMPARE(Gaming::read(own), Gaming::read(text));
        QCOMPARE(Gaming::edit(own, { { u"PROTON_FRAME_RATE"_s, QString() } }, game), text);
        QCOMPARE(Gaming::edit(u"[steam:730]\nA = 1\n\n[global]\nB = 1\n"_s, { { u"A"_s, QString() } }, game), u"\n[global]\nB = 1\n"_s);
        QCOMPARE(Gaming::edit(u"[steam:730]\n# mine\nA = 1\n"_s, { { u"A"_s, QString() } }, game), u"[steam:730]\n# mine\n"_s);

        // Through the link of the dotfiles.
        const QString real = m_home.filePath(u"dots/proton"_s);
        write(real + u"/config.ini"_s, text.toUtf8());
        QDir().mkpath(m_home.filePath(u".config"_s));
        QVERIFY(QFile::link(real, m_home.filePath(u".config/proton"_s)));
        Gaming gaming;
        QVERIFY(gaming.writable());
        gaming.set({ { u"PROTON_FRAME_RATE"_s, u"60"_s } });
        QCOMPARE(gaming.everywhere()[u"PROTON_FRAME_RATE"_s].toString(), u"60"_s);
        gaming.set({ { u"A"_s, u"1\nB = 2"_s } });
        QVERIFY(!gaming.everywhere().contains(u"B"_s) && !gaming.everywhere().contains(u"A"_s));
        QVERIFY(QFileInfo(m_home.filePath(u".config/proton"_s)).isSymLink());
        QFile file(real + u"/config.ini"_s);
        QVERIFY(file.open(QIODevice::ReadOnly) && file.readAll().contains("PROTON_FRAME_RATE = 60"));
    }

    // Two disks, the videos stay, and nothing goes while a game runs.
    void shaders()
    {
        const QByteArray data(100000, 'x');
        const QString cache = m_home.filePath(u".cache"_s);
        const QString other = m_home.filePath(u"disk"_s);
        const QString steam = m_home.filePath(u".local/share/Steam/steamapps"_s);
        write(cache + u"/mesa_shader_cache/ab/cd"_s, data);
        write(cache + u"/nvidia/GLCache/hash/x.bin"_s, data);
        write(cache + u"/other/keep"_s, data);
        write(steam + u"/libraryfolders.vdf"_s, "\"libraryfolders\"\n{\n\"0\"\n{\n\"path\"\t\t\"" + m_home.path().toUtf8() + "/.local/share/Steam\"\n}\n\"1\"\n{\n\"path\"\t\t\"" + other.toUtf8() + "\"\n}\n}\n");
        write(steam + u"/shadercache/10/fozpipelinesv6/a"_s, data + data);
        write(steam + u"/shadercache/10/fozmediav1/video"_s, data);
        write(other + u"/steamapps/shadercache/20/a"_s, data);
        write(other + u"/steamapps/appmanifest_20.acf"_s, "\"AppState\"\n{\n\"appid\" \"20\"\n\"name\"\t\t\"A Game\"\n}\n");

        Shaders shaders;
        shaders.measure();
        QTRY_COMPARE(shaders.state(), u"ready"_s);
        QCOMPARE(shaders.folders().size(), 2);
        QVERIFY(shaders.driver() >= 200000);
        QCOMPARE(shaders.games().size(), 2);
        QCOMPARE(shaders.games()[0].toMap()[u"id"_s].toString(), u"10"_s);
        QCOMPARE(shaders.games()[1].toMap()[u"name"_s].toString(), u"A Game"_s);

        // A program with the name of the one that every Windows game has.
        const QString wine = m_home.filePath(u"wineserver"_s);
        QVERIFY(QFile::copy(QStandardPaths::findExecutable(u"bash"_s), wine));
        QProcess game;
        game.start(wine, { u"-c"_s, u"read x; true"_s });
        QVERIFY(game.waitForStarted());
        shaders.clear(u"driver"_s);
        QVERIFY(shaders.playing());
        QCOMPARE(shaders.state(), u"ready"_s);
        game.closeWriteChannel();
        QVERIFY(game.waitForFinished());

        shaders.clear(u"20"_s);
        QTRY_COMPARE(shaders.state(), u"ready"_s);
        QCOMPARE(shaders.games().size(), 1);
        QVERIFY(shaders.freed() >= 100000 && shaders.driver() >= 200000);
        shaders.clear(u"steam"_s);
        QTRY_COMPARE(shaders.state(), u"ready"_s);
        QCOMPARE(shaders.games().size(), 0);
        QVERIFY(QFileInfo::exists(steam + u"/shadercache/10/fozmediav1/video"_s));
        shaders.clear(u"driver"_s);
        QTRY_COMPARE(shaders.state(), u"ready"_s);
        QCOMPARE(shaders.driver(), 0.0);
        QVERIFY(QFileInfo(cache + u"/nvidia/GLCache"_s).isDir());
        QVERIFY(QFileInfo::exists(cache + u"/other/keep"_s));
    }

    void games()
    {
        const QString steam = m_home.filePath(u".local/share/Steam"_s);
        const auto install = [&](const QString &id, const QByteArray &name) { write(steam + u"/steamapps/appmanifest_%1.acf"_s.arg(id), "\"AppState\"\n{\n\"name\"\t\t\"" + name + "\"\n}\n"); };
        install(u"100"_s, "Zed");
        install(u"200"_s, "alpha");
        install(u"300"_s, "Proton Experimental");
        write(steam + u"/config/config.vdf"_s, "\"CompatToolMapping\"\n{\n\"0\"\n{\n\"name\"\t\t\"proton-wineland-latest-v3\"\n}\n\"100\"\n{\n\"name\"\t\t\"proton_experimental\"\n}\n}\n");
        write(steam + u"/appcache/librarycache/200/0123abcd/library_header.jpg"_s, "x");
        Gaming gaming;
        QSignalSpy found(&gaming, &Gaming::changed);
        gaming.findGames();
        QVERIFY(!gaming.searched());
        QTRY_VERIFY(gaming.searched());
        const auto game = [&](const QString &id) {
            for (const QVariant &one : gaming.games())
                if (one.toMap()[u"id"_s] == id)
                    return one.toMap();
            return QVariantMap();
        };
        QVERIFY(game(u"300"_s).isEmpty());
        QCOMPARE(gaming.games().last().toMap()[u"name"_s].toString(), u"Zed"_s);
        install(u"100"_s, "Zed\"\n\"LastPlayed\"\t\t\"1767000000");
        found.clear();
        gaming.findGames();
        QTRY_COMPARE(found.count(), 1);
        QCOMPARE(gaming.games().first().toMap()[u"name"_s].toString(), u"Zed"_s);
        QVERIFY(!game(u"100"_s)[u"wineland"_s].toBool() && game(u"200"_s)[u"wineland"_s].toBool());
        QVERIFY(game(u"200"_s)[u"banner"_s].toString().endsWith(u"/200/0123abcd/library_header.jpg"_s));
        QCOMPARE(game(u"100"_s)[u"banner"_s].toString(), QString());

        // Started by Steam. Only a game of the list.
        const QString steamLine = m_home.filePath(u"steam-line"_s);
        write(m_home.filePath(u"bin/steam"_s), "#!/bin/sh\necho \"$1\" > \"" + steamLine.toUtf8() + "\"\n");
        QFile::setPermissions(m_home.filePath(u"bin/steam"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", m_home.filePath(u"bin"_s).toUtf8() + ':' + path);
        QVERIFY(!gaming.play(u"300"_s));
        QVERIFY(gaming.play(u"200"_s));
        QTRY_COMPARE(QFileInfo(steamLine).size(), qint64(sizeof "steam://rungameid/200"));
        qputenv("PATH", path);

        gaming.setGame(u"200"_s, { { u"PROTON_FRAME_RATE"_s, u"90"_s } });
        gaming.setGame(u"2]"_s, { { u"BAD"_s, u"1"_s } });
        QCOMPARE(game(u"200"_s)[u"variables"_s].toMap(), (QVariantMap { { u"PROTON_FRAME_RATE"_s, u"90"_s } }));
        QVERIFY(!gaming.everywhere().contains(u"BAD"_s) && gaming.everywhere()[u"PROTON_FRAME_RATE"_s] != u"90"_s);
    }

    void performance()
    {
        Gaming gaming;
        qputenv("NIHILITY_CENTER_PERFORMANCE", "/nowhere");
        QCOMPARE(gaming.performance(), QString()); // this system has no choice
        qputenv("NIHILITY_CENTER_PERFORMANCE", "/proc/self/exe");
        QCOMPARE(gaming.performance(), u"always"_s);
        gaming.setPerformance(u"game"_s);
        QCOMPARE(gaming.performance(), u"game"_s);
        gaming.setPerformance(u"always"_s);
        QCOMPARE(gaming.performance(), u"always"_s);
        QVERIFY(!gaming.failed());
    }

    void cards()
    {
        QCOMPARE(Gaming::card(0x10de, 0x2684), u"rtx"_s); // RTX 4090
        QCOMPARE(Gaming::card(0x10de, 0x1f82), u"gtx"_s); // GTX 1650
        QCOMPARE(Gaming::card(0x10de, 0x1f02), u"rtx"_s); // RTX 2070
        QCOMPARE(Gaming::card(0x1002, 0x7550), u"rx9000"_s); // RX 9070
        QCOMPARE(Gaming::card(0x1002, 0x744c), u"rx7000"_s); // RX 7900
        QCOMPARE(Gaming::card(0x1002, 0x73bf), u"rx6000"_s); // RX 6800
        QCOMPARE(Gaming::card(0x1002, 0x731f), u"amd"_s); // RX 5700
        QCOMPARE(Gaming::card(0x8086, 0x56a0), u"arc"_s); // A770
    }
};

QTEST_GUILESS_MAIN(TestGaming)
#include "gaming.moc"
