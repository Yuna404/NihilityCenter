// The flake.nix of someone else: every usual way to write it gets the lines, and a doubt changes nothing.
#include "../src/flakefile.h"

#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTest>

using namespace Qt::StringLiterals;

class TestFlakeFile : public QObject {
    Q_OBJECT

    // The text is still Nix, for the computers that have it.
    static bool parses(const QString &text)
    {
        static const QString nix = QStandardPaths::findExecutable(u"nix-instantiate"_s);
        if (nix.isEmpty())
            return true;
        QTemporaryFile file;
        if (!file.open())
            return false;
        file.write(text.toUtf8());
        file.close();
        QProcess process;
        process.start(nix, { u"--parse"_s, file.fileName() });
        process.waitForFinished();
        return process.exitCode() == 0;
    }

private slots:
    void written_data()
    {
        QTest::addColumn<QString>("flake");
        QTest::addColumn<QString>("name"); // how the modules are reached
        QFile file(QFINDTESTDATA("flake-traps.nix"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString traps = QString::fromUtf8(file.readAll());
        QTest::newRow("usual") << uR"({
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";
  };
  outputs = { self, nixpkgs, ... }@inputs: {
    nixosConfigurations.pc = nixpkgs.lib.nixosSystem {
      modules = [
        ./configuration.nix
      ];
    };
  };
})"_s << u"inputs.nihility-center"_s;
        QTest::newRow("short inputs") << uR"({
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";
  outputs = { self, nixpkgs }: {
    nixosConfigurations."pc" = nixpkgs.lib.nixosSystem { system = "x86_64-linux"; modules = [ ./configuration.nix ]; };
  };
})"_s << u"nihility-center"_s;
        QTest::newRow("one name") << uR"({
  inputs = { nixpkgs.url = "github:NixOS/nixpkgs"; };
  outputs = inputs: { nixosConfigurations.pc = inputs.nixpkgs.lib.nixosSystem { modules = [ ]; }; };
})"_s << u"inputs.nihility-center"_s;
        QTest::newRow("traps") << traps << u"nihility-center"_s;
    }
    void written()
    {
        QFETCH(QString, flake);
        QFETCH(QString, name);
        QVERIFY(parses(flake));
        const FlakeFile::Answer answer = FlakeFile::addStore(flake, { u"pc"_s, !flake.contains("other ="_L1), u"github:Yuna404/NihilityCenter"_s, u"nixpkgs"_s });
        QCOMPARE(answer.problem, QString());
        QVERIFY2(parses(answer.text), qPrintable(answer.text));
        QCOMPARE(answer.text.count(name + u".nixosModules.default"_s), 1);
        QCOMPARE(answer.text.count(u"github:Yuna404/NihilityCenter"_s), 1);
        QVERIFY(answer.text.indexOf(u"nihility-center.nix"_s) > answer.text.indexOf(u"./other.nix"_s));
        // Nothing of the person is lost: without what was added, it is the same text.
        qsizetype place = 0;
        for (const QChar letter : flake) {
            place = answer.text.indexOf(letter, place);
            QVERIFY(place >= 0);
            ++place;
        }
    }
    void refused_data()
    {
        QTest::addColumn<QString>("flake");
        QTest::newRow("empty") << QString();
        QTest::newRow("cut") << u"{ inputs = { nixpkgs.url = \"x\"; "_s;
        QTest::newRow("no outputs") << u"{ inputs = { }; }"_s;
        QTest::newRow("another computer") << u"{ outputs = { nixpkgs, ... }: { nixosConfigurations = { a = nixpkgs.lib.nixosSystem { modules = [ ]; }; b = nixpkgs.lib.nixosSystem { modules = [ ]; }; }; }; }"_s;
        QTest::newRow("no list") << u"{ outputs = { nixpkgs, ... }: { nixosConfigurations.pc = nixpkgs.lib.nixosSystem { modules = import ./modules.nix; }; }; }"_s;
    }
    void refused()
    {
        QFETCH(QString, flake);
        const FlakeFile::Answer answer = FlakeFile::addStore(flake, { u"pc"_s, false, u"github:Yuna404/NihilityCenter"_s, u"nixpkgs"_s });
        QVERIFY(!answer.problem.isEmpty());
        QVERIFY(answer.text.isEmpty());
    }
    void quoted()
    {
        QCOMPARE(FlakeFile::quoted(u"a\"b\\c${d}"_s), u"\"a\\\"b\\\\c\\${d}\""_s);
    }
};

QTEST_GUILESS_MAIN(TestFlakeFile)
#include "flakefile.moc"
