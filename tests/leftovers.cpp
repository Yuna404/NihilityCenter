// What an application left in the home folder: only its own things are found, and nothing precious can be deleted.
#include "../src/leftovers.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestLeftovers : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;

    QString at(const QString &path) const { return QDir(m_home.path()).canonicalPath() + u'/' + path; }
    void file(const QString &path)
    {
        QVERIFY(QDir().mkpath(QFileInfo(at(path)).path()));
        QFile file(at(path));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("x");
    }
    // "+" for what is certain, "?" for what only looks like it
    QStringList found(const Leftovers::Names &names) const
    {
        QStringList list;
        for (const Leftovers::Found &item : Leftovers::find(names))
            list << (item.sure ? u'+' : u'?') + item.path.mid(at({}).size());
        list.sort();
        return list;
    }

private slots:
    void init()
    {
        for (const char *name : { "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME" })
            qunsetenv(name);
        qputenv("HOME", QFile::encodeName(QDir(m_home.path()).canonicalPath()));
    }
    void usual()
    {
        for (const QString &path : { u".config/gimp/gimprc"_s, u".cache/gimp/x"_s, u".local/share/gimp/x"_s, u".config/gimprc"_s, u".config/GIMP-plugins/x"_s, u".config/gimpressionist/x"_s, u"gimp/drawing.xcf"_s,
                 u".config/company/gimp/x"_s, u".ssh/id"_s, u".config/autostart/org.gimp.GIMP.desktop"_s })
            file(path);
        Leftovers::Names names;
        names.exact = { u"gimp"_s };
        names.files = { u"org.gimp.gimp"_s };
        // The folder "gimp" of the user and the names that only start the same stay out.
        QCOMPARE(found(names), QStringList({ u"+.cache/gimp"_s, u"+.config/autostart/org.gimp.GIMP.desktop"_s, u"+.config/gimp"_s, u"+.config/gimprc"_s, u"+.local/share/gimp"_s, u"?.config/company/gimp"_s }));
        // Another application that stays has the same name.
        names.others = { u"gimp"_s };
        QCOMPARE(found(names), QStringList());
    }
    void precious()
    {
        for (const QString &path : { u".config/keepassxc/x"_s, u".config/thunderbird/x"_s, u".config/systemd/user/x"_s, u".local/share/keyrings/x"_s, u".gnupg/x"_s })
            file(path);
        Leftovers::Names names;
        // Passwords and mails are shown, never ticked. What the session uses is not even shown.
        names.exact = { u"keepassxc"_s, u"thunderbird"_s, u"systemd"_s, u"keyrings"_s, u"gnupg"_s, u"ssh"_s };
        QCOMPARE(found(names), QStringList({ u"?.config/keepassxc"_s, u"?.config/thunderbird"_s }));
    }
    void flatpak()
    {
        file(u".var/app/org.example.One/data/x"_s);
        file(u".var/app/org.example.Two/data/x"_s);
        file(u".local/share/flatpak/overrides/org.example.One"_s);
        Leftovers::Names names;
        names.flatpak = u"org.example.One"_s;
        QCOMPARE(found(names), QStringList({ u"+.local/share/flatpak/overrides/org.example.One"_s, u"+.var/app/org.example.One"_s }));
        // A name that climbs leads nowhere.
        names.flatpak = u"../.."_s;
        QCOMPARE(found(names), QStringList());
    }
    void allowed()
    {
        file(u"NixOS/flake.nix"_s);
        file(u".config/app/x"_s);
        const QStringList kept { at(u"NixOS"_s) };
        QVERIFY(Leftovers::allowed(at(u".config/app"_s), kept));
        for (const QString &path : { u"/etc"_s, u"/"_s, QDir(m_home.path()).canonicalPath(), at(u".config"_s), at(u".local"_s), at(u".local/share"_s), at(u".config/app/../../NixOS"_s), at(u"NixOS"_s), at(u"NixOS/flake.nix"_s), at(u".config/nothing"_s), QString() })
            QVERIFY2(!Leftovers::allowed(path, kept), qPrintable(path));
        // A link, and a folder that the configuration wrote.
        QVERIFY(QFile::link(at(u"NixOS"_s), at(u".config/link"_s)));
        QVERIFY(!Leftovers::allowed(at(u".config/link"_s), kept));
        file(u".config/managed/x"_s);
        QVERIFY(QFile::link(u"/nix/store/abc-home-manager-files/y"_s, at(u".config/managed/y"_s)));
        QVERIFY(!Leftovers::allowed(at(u".config/managed"_s), kept));
    }
};

QTEST_GUILESS_MAIN(TestLeftovers)
#include "leftovers.moc"
