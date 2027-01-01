// One card for each application: what is special stays in its page, and nothing else is hidden.
#include "../src/catalog.h"
#include "../src/channels.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestCatalog : public QObject {
    Q_OBJECT

    static void write(const QString &path, const QByteArray &text)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
    }
    static QStringList names(const QVariantList &apps)
    {
        QStringList result;
        for (const QVariant &app : apps)
            result << app.toMap()[u"attribute"_s].toString();
        result.sort();
        return result;
    }

private slots:
    void editions()
    {
        QStandardPaths::setTestModeEnabled(true);
        QTemporaryDir flake;
        write(flake.filePath(u"flake.lock"_s), R"({ "root": "root", "nodes": { "root": { "inputs": { "nixpkgs": "nixpkgs" } },
            "nixpkgs": { "locked": { "narHash": "test", "rev": "test" }, "original": { "repo": "nixpkgs", "ref": "nixos-26.11" } } } })");

        QJsonObject list;
        const auto add = [&list](const QString &attribute, const QString &package, const QString &version, const QString &summary) {
            list.insert(u"legacyPackages.x86_64-linux."_s + attribute, QJsonObject { { u"pname"_s, package }, { u"version"_s, version }, { u"description"_s, summary } });
        };
        const QString browser = u"Web browser built from Firefox source tree"_s;
        add(u"firefox"_s, u"firefox"_s, u"162"_s, browser);
        add(u"firefox-esr"_s, u"firefox"_s, u"153"_s, browser);
        add(u"firefox-beta-unwrapped"_s, u"firefox-beta-unwrapped"_s, u"163"_s, browser);
        add(u"firefox-bin"_s, u"firefox-bin"_s, u"162"_s, u"Mozilla Firefox, free web browser (binary package)"_s);
        add(u"firefox-beta-bin"_s, u"firefox-beta-bin"_s, u"163"_s, browser);
        add(u"firefox_decrypt"_s, u"firefox_decrypt"_s, u"1"_s, u"Tool to extract passwords from profiles of Mozilla Firefox"_s);
        add(u"gimp"_s, u"gimp"_s, u"3"_s, u"GNU Image Manipulation Program"_s);
        add(u"gimp3"_s, u"gimp"_s, u"3"_s, u"GNU Image Manipulation Program"_s);
        add(u"gimp3-with-plugins"_s, u"gimp-with-plugins"_s, u"3"_s, u"GNU Image Manipulation Program with plugins"_s);
        add(u"guile"_s, u"guile"_s, u"3"_s, u"Embeddable implementation of the Scheme language"_s);
        add(u"guile-git"_s, u"guile-git"_s, u"0"_s, u"Bindings to Libgit2 for GNU Guile"_s);

        add(u"backintime"_s, u"backintime-qt"_s, u"1"_s, u"Simple backup tool for Linux"_s);
        add(u"backintime-qt"_s, u"backintime-qt"_s, u"1"_s, u"Simple backup tool for Linux"_s);

        const QString hash = Channels(flake.path()).current().hash;
        QVERIFY(!hash.isEmpty());
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        QVERIFY(QDir().mkpath(cache));
        write(cache + u"/nixpkgs-"_s + QString::fromLatin1(QCryptographicHash::hash(hash.toUtf8(), QCryptographicHash::Sha256).toHex().first(16)) + u".json"_s,
            QJsonDocument(list).toJson());

        Channels channels(flake.path());
        Catalog catalog(flake.path(), true, &channels);
        catalog.load();
        QTRY_VERIFY(catalog.count() > 0);

        QCOMPARE(names(catalog.search(u"firefox"_s)), QStringList({ u"firefox"_s, u"firefox_decrypt"_s }));
        QCOMPARE(names(catalog.search(u"firefox esr"_s)), QStringList({ u"firefox-esr"_s }));
        QCOMPARE(names(catalog.search(u"gimp"_s)), QStringList({ u"gimp"_s }));
        QCOMPARE(names(catalog.search(u"gimp3"_s)), QStringList({ u"gimp3"_s, u"gimp3-with-plugins"_s }));
        QCOMPARE(names(catalog.search(u"Back in Time"_s)), QStringList({ u"backintime"_s }));
        QCOMPARE(names(catalog.search(u"embeddâble"_s)), QStringList({ u"guile"_s }));
        QCOMPARE(names(catalog.search(u"fierfox"_s)), QStringList());
        QCOMPARE(names(catalog.near(u"fierfox"_s)), QStringList({ u"firefox"_s }));
        QCOMPARE(names(catalog.near(u"gmip"_s)), QStringList({ u"gimp"_s }));
        QCOMPARE(names(catalog.near(u"zzzzzz"_s)), QStringList());
        QCOMPARE(names(catalog.search(u"backintime"_s)), QStringList({ u"backintime"_s }));
        QCOMPARE(names(catalog.search(u"guile"_s)), QStringList({ u"guile"_s, u"guile-git"_s }));
        // Flathub sorts the applications: without it, the known ones of nixpkgs are still shown.
        QCOMPARE(catalog.featured().size(), 2);
        QCOMPARE(names(catalog.category(u"WebBrowser"_s)), QStringList({ u"firefox"_s }));
        QCOMPARE(names(catalog.category(u"Graphics"_s)), QStringList({ u"gimp"_s }));
        QCOMPARE(names(catalog.category(u"Education"_s)), QStringList());
        QCOMPARE(names(catalog.app(u"nix:firefox"_s)[u"editions"_s].toList()), QStringList({ u"firefox-beta-bin"_s, u"firefox-beta-unwrapped"_s, u"firefox-bin"_s, u"firefox-esr"_s }));
        QCOMPARE(names(catalog.app(u"nix:gimp"_s)[u"editions"_s].toList()), QStringList({ u"gimp3"_s, u"gimp3-with-plugins"_s }));
        QCOMPARE(catalog.app(u"nix:firefox-esr"_s)[u"edition"_s].toString(), u"calm"_s);
        QCOMPARE(catalog.app(u"nix:firefox-beta-bin"_s)[u"edition"_s].toString(), u"test"_s);
        QCOMPARE(catalog.app(u"nix:firefox-beta-unwrapped"_s)[u"edition"_s].toString(), u"parts"_s);
    }
};

QTEST_GUILESS_MAIN(TestCatalog)
#include "catalog.moc"
