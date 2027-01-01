#include "../src/services.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

// The services with a pretended systemctl, tailscale and pkexec.
class TestServices : public QObject {
    Q_OBJECT

    QTemporaryDir m_home;
    QString path(const QString &name) const { return m_home.filePath(name); }
    void put(const QString &name, const QByteArray &text) const
    {
        QDir().mkpath(QFileInfo(path(name)).path());
        QFile file(path(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    static QString text(const QString &name)
    {
        QFile file(name);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }
    QStringList calls() const { return text(path(u"calls"_s)).split(u'\n', Qt::SkipEmptyParts); }
    static QVariant state(const Services &services, const QString &id, const QString &name) { return services.states()[id].toMap()[name]; }

private slots:
    void initTestCase()
    {
        // The units that run are files in "on". Each call is written down, except the questions.
        put(u"bin/systemctl"_s, R"(#!/bin/sh
cd "$FAKE"
user=; [ "$1" = --user ] && { user=--user; shift; }
verb=$1; shift
if [ "$verb" = show ]; then
    while [ "$1" != -- ]; do shift; done; shift
    first=1
    for unit; do
        [ $first ] || echo
        first=
        echo "Id=$unit"; [ -e "on/$unit" ] && echo ActiveState=active || echo ActiveState=inactive
    done
    exit
fi
echo "systemctl $user $verb $*" >> calls
[ -e refuse ] && { cat refuse; exit 1; }
shift
for unit; do [ "$verb" = start ] && touch "on/$unit" || rm -f "on/$unit"; done
)");
        put(u"bin/tailscale"_s, R"(#!/bin/sh
cd "$FAKE"
[ "$1" = status ] && { [ -e connected ] && echo '{"BackendState":"Running"}' || echo '{"BackendState":"NeedsLogin"}'; exit; }
echo "tailscale $*" >> calls
[ "$1" = set ] && { touch operator; exit; }
[ -e operator ] || { echo "Access denied: checkprefs access denied"; exit 1; }
touch connected
)");
        put(u"bin/pkexec"_s, "#!/bin/sh\n[ -e \"$FAKE/refuse\" ] && exit 126\nexec \"$@\"\n");
        QDir(m_home.path()).mkdir(u"on"_s);
        qputenv("FAKE", m_home.path().toUtf8());
        qputenv("PATH", path(u"bin"_s).toUtf8() + ':' + qgetenv("PATH"));
        qputenv("USER", "someone");
    }
    void init()
    {
        for (const QString &name : { u"calls"_s, u"refuse"_s, u"operator"_s, u"connected"_s })
            QFile::remove(path(name));
    }

    // Each choice of the window exists in the modules, and has its words.
    void catalogue()
    {
        const QString modules = text(QStringLiteral(SOURCE "/nix/services.nix")) + text(QStringLiteral(SOURCE "/nix/desktops.nix"));
        const QString words = text(QStringLiteral(SOURCE "/qml/Tr.qml"));
        const Services services({}, {});
        QVERIFY(services.items().size() > 30);
        QStringList seen;
        for (const QVariant &value : services.items()) {
            const QVariantMap item = value.toMap();
            const QString id = item[u"id"_s].toString();
            QVERIFY2(!seen.contains(id), qPrintable(id));
            seen << id;
            QVERIFY2(QRegularExpression(u"^    (\""_s + id + u"\"|"_s + id + u")( =|\\.|\\s*$)"_s, QRegularExpression::MultilineOption).match(modules).hasMatch(), qPrintable(id + u" is not in the modules"_s));
            for (const QString &kind : { u"sv-"_s, u"svText-"_s, u"svNote-"_s })
                QVERIFY2(words.contains(u'"' + kind + id + u"\":"_s), qPrintable(kind + id));
            for (const QVariant &box : item[u"boxes"_s].toList()) {
                const QString name = box.toMap()[u"name"_s].toString();
                QVERIFY2(words.contains(name == "autostart"_L1 ? u"\"svBox-autostart\":"_s : u"\"svBox-"_s + id + u'-' + name + u"\":"_s), qPrintable(id + u' ' + name));
                QVERIFY2(modules.contains(u"box \""_s + name + u'"'), qPrintable(id + u' ' + name));
            }
        }
        QVERIFY(Services({ u"docker"_s }, {}).behind(u"docker"_s).isEmpty());
        QCOMPARE(services.behind(u"lazydocker"_s), u"docker"_s);
    }

    void sessions()
    {
        put(u"sessions"_s, "login greetd\ndesktop umbriel\ndesktop my-own\n");
        const Services services({}, path(u"sessions"_s));
        QCOMPARE(services.login(), u"greetd"_s);
        QCOMPARE(services.others(), QStringList { u"my-own"_s });
        qputenv("XDG_CURRENT_DESKTOP", "ubuntu:GNOME");
        QCOMPARE(services.desktop(), u"gnome"_s);
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        QCOMPARE(services.desktop(), u"plasma"_s);
        qputenv("XDG_CURRENT_DESKTOP", "Unknown");
        QCOMPARE(services.desktop(), QString());
    }

    void startsAndStops()
    {
        put(u"on/sshd.service"_s, "");
        Services services({}, {});
        services.refresh();
        QTRY_COMPARE(state(services, u"ssh"_s, u"active"_s), true);
        QCOMPARE(state(services, u"docker"_s, u"active"_s), false);

        services.run(u"docker"_s, true);
        QCOMPARE(services.working(), u"docker"_s);
        services.run(u"ssh"_s, false); // one at a time
        QTRY_COMPARE(state(services, u"docker"_s, u"active"_s), true);
        QVERIFY(services.working().isEmpty() && services.failed().isEmpty());
        services.run(u"docker"_s, false);
        QTRY_COMPARE(state(services, u"docker"_s, u"active"_s), false);
        services.run(u"sunshine"_s, true);
        QTRY_COMPARE(state(services, u"sunshine"_s, u"active"_s), true);
        services.run(u"localsend"_s, true); // nothing to start
        QVERIFY(services.working().isEmpty());
        QCOMPARE(calls(), (QStringList { u"systemctl  start -- docker.service"_s, u"systemctl  stop -- docker.service docker.socket"_s, u"systemctl --user start -- sunshine.service"_s }));
    }

    void refused()
    {
        Services services({}, {});
        put(u"refuse"_s, "Failed to start jellyfin.service: Access denied\n");
        services.run(u"jellyfin"_s, true);
        QTRY_COMPARE(services.failed(), u"jellyfin"_s);
        QCOMPARE(services.problem(), u"svPassword"_s);
        put(u"refuse"_s, "Job for jellyfin.service failed.\n");
        services.run(u"jellyfin"_s, true);
        QCOMPARE(services.failed(), QString());
        QTRY_COMPARE(services.problem(), u"svFailed"_s);
        QCOMPARE(services.failed(), u"jellyfin"_s);
    }

    // Turned on elsewhere: it is given to this user once, with the password, then asked again.
    void tailscale()
    {
        put(u"on/tailscaled.service"_s, "");
        Services services({}, {});
        services.connectTailscale();
        QTRY_COMPARE(state(services, u"tailscale"_s, u"connected"_s), true);
        QCOMPARE(calls(), (QStringList { u"tailscale up"_s, u"tailscale set --operator=someone"_s, u"tailscale up"_s }));

        init();
        put(u"refuse"_s, "");
        services.connectTailscale();
        QTRY_COMPARE(services.failed(), u"tailscale"_s);
        QCOMPARE(services.problem(), u"svPassword"_s);
        QCOMPARE(calls(), QStringList { u"tailscale up"_s });
    }
};

QTEST_GUILESS_MAIN(TestServices)
#include "services.moc"
