// The files of the screens and their places. Built with -DBUILD_TESTING=ON, run by ctest.
#include "../src/screenfile.h"
#include "../src/screens.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestScreens : public QObject {
    Q_OBJECT

    static void put(const QString &path, const QString &text)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text.toUtf8());
    }
    static Screen screen(const QString &name, int x, int y, int width, int height)
    {
        Screen one;
        one.name = name;
        one.mode = { width, height, 60000, true };
        one.position = { x, y };
        return one;
    }

private slots:
    void niriKeepsTheRest()
    {
        const QString before = u"// output \"DP-1\" { off }\n/-output \"DP-1\" { scale 9; }\noutput \"dp-1\" { // mine\n    mode \"1920x1080@60.000\" // tv\n    off\n"
                               "    layout { gaps 4; }\n    modeline 173.00 1920 2048 2248 2576 1080 1083 1088 1120 \"-hsync\" \"+vsync\"\n}\nbinds { Mod+T { spawn \"a}b\"; } }\n"_s;
        const QString after = u"// output \"DP-1\" { off }\n/-output \"DP-1\" { scale 9; }\noutput \"dp-1\" { // mine\n    mode \"2560x1440@59.951\" // tv\n"
                              "    layout { gaps 4; }\n    position x=0 y=-5\n    scale 1.5\n    variable-refresh-rate\n}\nbinds { Mod+T { spawn \"a}b\"; } }\n"_s;
        const QVariantMap values { { u"enabled"_s, true }, { u"mode"_s, u"2560x1440@59.951"_s }, { u"position"_s, QPoint(0, -5) }, { u"scale"_s, 1.5 }, { u"vrr"_s, u"on"_s } };
        QCOMPARE(ScreenFile::editNiri(before, u"dp-1"_s, u"DP-1"_s, values), after);
        QCOMPARE(ScreenFile::niriVrr(after, u"DP-1"_s), u"on"_s);
        // The same choice again changes nothing.
        QCOMPARE(ScreenFile::editNiri(after, u"dp-1"_s, u"DP-1"_s, values), after);
    }
    void niriOtherShapes()
    {
        const QVariantMap values { { u"scale"_s, 2.0 } };
        QCOMPARE(ScreenFile::editNiri(u"output \"A\" { off; }"_s, u"A"_s, u"A"_s, values), u"output \"A\" { off; \n    scale 2.0\n}"_s);
        QCOMPARE(ScreenFile::editNiri(u"output \"A\"\nx"_s, u"A"_s, u"A"_s, values), u"output \"A\" {\n    scale 2.0\n}\nx"_s);
        QCOMPARE(ScreenFile::editNiri(u"x"_s, {}, u"A"_s, values), u"x\n\noutput \"A\" {\n    scale 2.0\n}\n"_s);
        QVERIFY(ScreenFile::editNiri(u"output \"A\" { off"_s, u"A"_s, u"A"_s, values).isNull());
    }
    void umbrielKeepsTheRest()
    {
        const QString before = u"# mine\n[output.DP-1]\nmode = \"3840x2160@160\" # fast\nposition = [\n  2560, # left\n  0\n]\nworkspaces = 3\n\n[output.DP-1.layout]\nmode = \"dwindle\"\n"_s;
        const QString after = u"# mine\n[output.DP-1]\nmode = \"3840x2160@120.000\" # fast\nposition = [0, 0]\nworkspaces = 3\nvrr = \"always\"\n\n[output.DP-1.layout]\nmode = \"dwindle\"\n"_s;
        const QVariantMap values { { u"mode"_s, u"3840x2160@120.000"_s }, { u"position"_s, QPoint(0, 0) }, { u"vrr"_s, u"always"_s } };
        QCOMPARE(ScreenFile::editUmbriel(before, u"DP-1"_s, u"DP-1"_s, values), after);
        QCOMPARE(ScreenFile::editUmbriel(u""_s, {}, u"DP-1"_s, { { u"scale"_s, 1.25 } }), u"[output.DP-1]\nscale = 1.25\n"_s);
        QCOMPARE(ScreenFile::editUmbriel(u"[output.\"A B 1\"]"_s, u"A B 1"_s, u"DP-1"_s, { { u"enabled"_s, false } }), u"[output.\"A B 1\"]\nenabled = false"_s);
    }
    void findsTheFile()
    {
        QTemporaryDir folder;
        const QString root = folder.filePath(u"root"_s);
        const QString one = folder.filePath(u"one"_s);
        const QString outputs = folder.filePath(u"outputs.toml"_s);
        const QStringList names { u"DP-1"_s, u"Dell X 1"_s };

        // Niri takes the first one, included or not.
        put(root, u"include \"one\"\noutput \"DP-1\" { }\n"_s);
        put(one, u"output \"dell x 1\" { }\n"_s);
        QCOMPARE(ScreenFile::findNiri(root, names).file, one);
        QCOMPARE(ScreenFile::findNiri(root, names).section, u"dell x 1"_s);

        // Umbriel takes the monitor before the port, and the last file.
        put(root, u"[include]\nfiles = [\n  \"one\", # \"no\"\n  \"outputs.toml\",\n]\n"_s);
        put(one, u"[output.DP-1]\nscale = 1\n"_s);
        put(outputs, u""_s);
        QCOMPARE(ScreenFile::findUmbriel(root, names).file, one);
        QCOMPARE(ScreenFile::findUmbriel(root, { u"DP-2"_s }).file, outputs);
        QVERIFY(ScreenFile::findUmbriel(root, { u"DP-2"_s }).section.isEmpty());
        put(outputs, u"[output.\"Dell X 1\"]\n"_s);
        QCOMPARE(ScreenFile::findUmbriel(root, names).section, u"Dell X 1"_s);
    }
    void places()
    {
        // Dropped over the right half: it goes on the right, aligned.
        QList<Screen> screens { screen(u"A"_s, 0, 0, 1920, 1080), screen(u"B"_s, 1500, 60, 1920, 1080) };
        Screens::arrange(&screens, u"B"_s);
        QCOMPARE(screens[1].position, QPoint(1920, 0));

        // On the left: the corner stays at zero.
        screens[1].position = { -2500, 0 };
        Screens::arrange(&screens, u"B"_s);
        QCOMPARE(screens[0].position, QPoint(1920, 0));
        QCOMPARE(screens[1].position, QPoint(0, 0));

        // The one of the middle leaves: no hole.
        screens = { screen(u"A"_s, 0, 0, 1000, 1000), screen(u"B"_s, 1000, 0, 1000, 1000), screen(u"C"_s, 2000, 0, 1000, 1000) };
        screens[1].position = { 3200, 0 };
        Screens::arrange(&screens, u"B"_s);
        QCOMPARE(screens[2].position, QPoint(1000, 0));
        QCOMPARE(screens[1].position, QPoint(2000, 0));

        // Turned and scaled.
        screens[0].transform = u"90"_s;
        screens[0].mode = { 2560, 1440, 60000, true };
        screens[0].scale = 1.5;
        QCOMPARE(screens[0].size(), QSize(960, 1707));
    }
};

QTEST_GUILESS_MAIN(TestScreens)
#include "screens.moc"
