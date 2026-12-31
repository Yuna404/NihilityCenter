#include "../src/nixerror.h"

#include <QtTest>

using namespace Qt::StringLiterals;

// What Nix 2.35 and NixOS 26.11 really write, shortened.
class NixErrorTest : public QObject {
    Q_OBJECT

private slots:
    void finds_data()
    {
        QTest::addColumn<QString>("log");
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("subject");
        const auto row = [](const char *key, const QString &log, const QString &subject = {}) { QTest::newRow(qPrintable(QString::fromLatin1(key) + subject)) << log << QString::fromLatin1(key).section(u'/', 0, 0) << subject; };
        const QString store = u"/nix/store/s10z6qhzzzfsbpzpspxganxpkv5wrf09-"_s;

        row("build", u"mypkg> foo.c:1: error: no\nerror: Cannot build '"_s + store + u"mypkg-1.0.drv'.\n       Reason: builder failed with exit code 3.\nerror: Cannot build '"_s + store + u"top.drv'.\n       Reason: 1 dependency failed."_s, u"mypkg-1.0"_s);
        row("build", u"error: builder for '"_s + store + u"big-1.0.drv' failed to produce output path for output 'out'"_s, u"big-1.0"_s);
        row("space", u"cc> fatal error: No space left on device\nerror: Cannot build '"_s + store + u"a.drv'.\n       Reason: builder failed with exit code 1."_s);
        row("boot", u"OSError: [Errno 28] No space left on device: '/boot/EFI/nixos/kernel.efi'"_s);
        row("hash", u"error: hash mismatch in fixed-output derivation '"_s + store + u"src.tar.drv':\n         specified: sha256-A\n            got:    sha256-B"_s, u"src.tar"_s);
        row("network", u"       error: Failed to open archive (Source threw exception: error: unable to download 'https://a.org/x': Could not resolve hostname (6) Could not resolve host: a.org)"_s);
        row("gone", u"       error: unable to download 'https://codeload.github.com/a/b/tar.gz/c': HTTP error 404\n              response body:"_s);
        row("limit", u"error: unable to download 'https://api.github.com/repos/a/b/commits/HEAD': HTTP error 403\n"_s);
        row("server", u"error: unable to download 'https://cache.nixos.org/a.narinfo': HTTP error 503"_s);
        row("unfree", u"error: Refusing to evaluate package 'steam-1.0' in /nix/store/x/package.nix:47 because it has an unfree license (‘unfree’)"_s, u"steam-1.0"_s);
        row("insecure", u"error: Refusing to evaluate package 'hello-2.12.3' in /nix/store/x/package.nix:14 because it is marked as insecure"_s, u"hello-2.12.3"_s);
        row("broken", u"error: Refusing to evaluate package 'hello-2.12.3' in /nix/store/x/package.nix:14 because it has problems:\n       - broken: This package is broken."_s, u"hello-2.12.3"_s);
        row("platform", u"error: Refusing to evaluate package 'hello-2.12.3' in /nix/store/x/package.nix:14 because it is not available on the requested hostPlatform:"_s, u"hello-2.12.3"_s);
        row("git", u"error: Path 'bad.nix' in the repository \"/home/a/f\" is not tracked by Git."_s, u"bad.nix"_s);
        row("syntax", u"error: syntax error, unexpected '}', expecting ';'"_s);
        row("missing", u"error: undefined variable 'foo'\n       at /nix/store/x"_s, u"foo"_s);
        row("missing", u"error: attribute 'nopackage' missing\n       at /nix/store/x"_s, u"nopackage"_s);
        row("option", u"error: The option `services.nope' does not exist. Definition values:"_s, u"services.nope"_s);
        row("conflict", u"error: The option `networking.hostName' has conflicting definition values:"_s, u"networking.hostName"_s);
        row("type", u"error: A definition for option `networking.firewall.enable' is not of type `boolean'."_s, u"networking.firewall.enable"_s);
        row("rule", u"       error:\n       Failed assertions:\n       - You must do X\n"_s, u"You must do X"_s);
        // Nix tried again after the warning, and it is a package that failed.
        row("build", u"warning: error: unable to download 'https://cache.nixos.org/a': HTTP error 503; retrying in 300 ms\nerror: Cannot build '"_s + store + u"late-2.drv'.\n       Reason: builder failed with exit code 1."_s, u"late-2"_s);
        // The end of what the package said, that Nix repeats.
        row("build", u"error: Cannot build '"_s + store + u"net-3.drv'.\n       Reason: builder failed with exit code 1.\n       Last 25 log lines:\n       > could not connect to server\n       > HTTP error 404"_s, u"net-3"_s);
        row("", u"error: something nobody ever saw"_s);
    }
    void finds()
    {
        QFETCH(QString, log);
        const NixError::Cause cause = NixError::find(log);
        QTEST(cause.key, "key");
        QTEST(cause.subject, "subject");
    }

    void showsOnlyTheFilesOfThePerson()
    {
        const QString log = u"at /nix/store/g0d5ssnzkmilzbgshczxfd94vfh7cpza-source/lib/modules.nix:4:1:\nerror: undefined variable 'foo'\n at /nix/store/npr3nyx4b9dp5apmn5p3vxv6h0g7s74r-source/apps/bad.nix:12:49:"_s;
        QCOMPARE(NixError::find(log, [](const QString &, const QString &name) { return name == "apps/bad.nix"_L1; }).place, u"apps/bad.nix:12"_s);
        QCOMPARE(NixError::find(log, [](const QString &, const QString &) { return false; }).place, QString());
    }

    void takesTheRightTry()
    {
        const QString log = u"nihility-center: building\nerror: one\nnihility-center: building\nerror: two\nnihility-center: installing\nstopping units"_s;
        QCOMPARE(NixError::lastTry(log, false), u"error: two"_s);
        QCOMPARE(NixError::lastTry(log, true), u"stopping units"_s);
    }

    void keepsTheUsefulPart()
    {
        const QString before = u"copying path\n"_s.repeated(5000);
        const QString text = NixError::excerpt(before + u"error: first\n"_s + u"x\n"_s.repeated(9000) + u"the end"_s);
        QVERIFY(text.size() < 6100 && text.contains("error: first"_L1) && text.endsWith("the end"_L1));
        QVERIFY(NixError::excerpt(before).size() <= 6000);
    }

    void hidesWhatIsPrivate()
    {
        const auto clean = [](const QString &text) { return NixError::clean(text, { u"zoe"_s, u"tour-de-zoe"_s, u"nixos"_s, u""_s }); };
        QCOMPARE(clean(u"/home/zoe/NixOS/a.nix"_s), u"~/NixOS/a.nix"_s);
        QCOMPARE(clean(u"home-manager-zoe.service, Zoe, zoetrope, nixos"_s), u"home-manager-[name].service, [name], zoetrope, nixos"_s);
        QVERIFY(!clean(u"nixosConfigurations.\"tour-de-zoe\""_s).contains("zoe"_L1));
        QCOMPARE(clean(u"https://me:hunter2@a.org/x?token=abc&b=1"_s), u"https://[secret]@a.org/x?token=[secret]&b=1"_s);
        QCOMPARE(clean(u"access-tokens = github.com=ghp_0123456789abcdefghij"_s), u"access-tokens = [secret]"_s);
        QCOMPARE(clean(u"password = \"a b\"; api_key: xyz;"_s), u"password = [secret]"_s);
        for (const QString &text : { u"  12|   hashedPassword = lib.mkForce \"$6$hunter2\";"_s, u"psk = ''hunter2 two'';"_s, u"  4|  psk = ''\n  5|    hunter2\n   |    ^\n  6|  '';"_s, u"password = \"a\\\"hunter2\""_s,
                 u"passwords = [ \"hunter2\" ];"_s, u"  4| passwords = [\n  5|   \"hunter2\"\n  6| ];"_s, u"password = if x then \"hunter2\" else null;"_s, u"presharedKey = \"hunter2\";"_s,
                 u"access-tokens = github.com=a gitlab.com=PAT:hunter2"_s, u"A definition for option `services.x.password' is not of type `string'. Definition values:\n       - In `/nix/store/x/a.nix':\n           {\n             a = \"hunter2\";\n           }"_s })
            QVERIFY2(!clean(text).contains("hunter2"_L1), qPrintable(clean(text)));
        QCOMPARE(clean(u"  4| password = \"a\";\n  5| enable = maybe;"_s), u"  4| password = [secret]\n  5| enable = maybe;"_s);
        // A file with such a name keeps its error, and a very long value hides what follows too.
        QCOMPARE(clean(u"src/token.cpp:12:5: error: expected\n at secrets.nix:3:1:\n  3| a b"_s), u"src/token.cpp:12:5: error: expected\n at secrets.nix:3:1:\n  3| a b"_s);
        QVERIFY(!clean(u"token="_s + QString(100000, u'x') + u"\npassword=hunter2"_s).contains("hunter2"_L1));
        // Only the values of the secret option go.
        QCOMPARE(clean(u"option `x.passwordFile' has values:\n  - In `a': ''\n      pw\n\n      pw\n    ''\n  Use mkForce\n  error: option `boot.foo' has values:\n  - In `b': 1"_s),
            u"option `x.passwordFile' has values:\n  - In `a': [secret]\n  Use mkForce\n  error: option `boot.foo' has values:\n  - In `b': 1"_s);
        QCOMPARE(clean(u"a1::b2, e2::e"_s), u"a1::b2, e2::e"_s);
        QCOMPARE(clean(u"fe80::1 and 2a01:e0a:12:3400::/64, std::bad_alloc, a::b"_s), u"[address] and [address]/64, std::bad_alloc, a::b"_s);
        QCOMPARE(clean(u"a.b@mail.org from 192.168.1.20:80 or fe80::1c2d:3e4f:5a6b:7c8d"_s), u"[mail] from [address]:80 or [address]"_s);
        // Versions, dates and places in files stay.
        const QString kept = u"/nix/store/s10z6qhzzzfsbpzpspxganxpkv5wrf09-chromium-1.2.3.4 a.nix:12:49: 12:11:53 (1002:744c) 580.95.05"_s;
        QCOMPARE(clean(kept), kept);
    }
};

QTEST_GUILESS_MAIN(NixErrorTest)
#include "nixerror.moc"
