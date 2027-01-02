// The settings, the rules, the shortcuts and the session of Niri and Umbriel in their files. Built with -DBUILD_TESTING=ON, run by ctest.
#include "../src/compositorfile.h"
#include "../src/desktop.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestCompositor : public QObject {
    Q_OBJECT

    QTemporaryDir m_folder;
    QString path(const QString &name) const { return m_folder.filePath(name); }
    void put(const QString &name, const QString &text) const
    {
        QDir().mkpath(QFileInfo(path(name)).path());
        QVERIFY(ConfigText::writeText(path(name), text));
    }
    // The change goes to the disk, like in the application.
    QString after(CompositorFile &file, const QString &name) const
    {
        for (auto it = file.changed().cbegin(); it != file.changed().cend(); ++it)
            ConfigText::writeText(it.key(), it.value());
        return ConfigText::readText(path(name));
    }
    static Setting one(const QString &path, const QString &type, const QString &kind = {}, const QVariant &fallback = {})
    {
        return { path, type, path.split(path.contains(u'/') ? u'/' : u'.'), kind, {}, fallback, false };
    }

private slots:
    void umbrielSettings()
    {
        put(u"config.toml"_s, u"[include]\nfiles = [\n  \"modules/look.toml\", # mine\n  'binds.toml',\n]\n[include.optional]\nfiles = [\"themes/umbriel.toml\", \"gone.toml\"]\n\n[general]\nautostart = []\n"_s);
        put(u"modules/look.toml"_s, u"# My look\n[appearance]\ncorner_radius = 15 # round\nblur = { enabled = true, radius = 4 }\n\n[layout]\ngap = 15\n"_s);
        put(u"binds.toml"_s, u"[keybinds]\n\"Mod+Q\" = { action = \"window-close\", repeat = false }\n\"Mod+1\" = \"workspace-switch --index 1\"\n"_s);
        put(u"themes/umbriel.toml"_s, u"[colors.border]\nfocused = \"#112233\"\n"_s);
        const QString root = path(u"config.toml"_s);

        auto file = CompositorFile::open(false, root);
        QCOMPARE(file->get(one(u"layout.gap"_s, u"int"_s)).toInt(), 15);
        QCOMPARE(file->get(one(u"appearance.blur.radius"_s, u"int"_s)).toInt(), 4);
        QVERIFY(!file->get(one(u"appearance.blur.passes"_s, u"int"_s)).isValid());
        file->set(one(u"appearance.corner_radius"_s, u"int"_s), 8);
        file->set(one(u"appearance.blur.radius"_s, u"int"_s), 9);
        file->set(one(u"appearance.blur.passes"_s, u"int"_s), 3);
        file->set(one(u"appearance.border_width"_s, u"int"_s), 5);
        file->set(one(u"appearance.shadow.enabled"_s, u"bool"_s), false);
        QCOMPARE(after(*file, u"modules/look.toml"_s),
            u"# My look\n[appearance]\ncorner_radius = 8 # round\nblur = { enabled = true, radius = 9, passes = 3 }\nborder_width = 5\n\n[layout]\ngap = 15\n\n[appearance.shadow]\nenabled = false\n"_s);
        QCOMPARE(file->changed().size(), 1);

        // The colors are written again by matugen: the main file wins over them.
        file = CompositorFile::open(false, root);
        file->set(one(u"colors.border.focused"_s, u"color"_s), u"#ffffff"_s);
        QVERIFY(after(*file, u"config.toml"_s).endsWith(u"\n[colors.border]\nfocused = \"#ffffff\"\n"_s));
        QCOMPARE(ConfigText::readText(path(u"themes/umbriel.toml"_s)), u"[colors.border]\nfocused = \"#112233\"\n"_s);
        QCOMPARE(CompositorFile::open(false, root)->get(one(u"colors.border.focused"_s, u"color"_s)).toString(), u"#ffffff"_s);
        QVERIFY(!file->failed());
    }

    void umbrielSession()
    {
        put(u"config.toml"_s, u"[general]\nautostart = [\n  \"one\",\n  \"two 'x'\", # second\n]\n\n[environment]\nA = \"1\"\nB = \"2\" # why\n"_s);
        auto file = CompositorFile::open(false, path(u"config.toml"_s));
        QCOMPARE(file->startup(), QStringList({ u"one"_s, u"two 'x'"_s }));
        file->addStartup(u"say \"hi\""_s);
        file->removeStartup(0);
        file->setEnvironment(u"B"_s, QString());
        file->setEnvironment(u"C"_s, u"x y"_s);
        QCOMPARE(after(*file, u"config.toml"_s), u"[general]\nautostart = [\n  \"two 'x'\",\n  \"say \\\"hi\\\"\", # second\n]\n\n[environment]\nA = \"1\"\nC = \"x y\"\n"_s);
        QCOMPARE(file->startup(), QStringList({ u"two 'x'"_s, u"say \"hi\""_s }));
        file->removeStartup(1);
        file->removeStartup(0);
        QCOMPARE(file->startup(), QStringList());
        QVERIFY(!file->failed());
    }

    // The main screen also takes the notifications of Steam.
    void toasts()
    {
        const QString before = u"[[window_rule]]\nmatch.title = [\n  \"^notificationtoasts_.+_desktop\",\n]\n\ndefault_position = { x = 0, y = 0, anchor = \"bottom_right\" }\ndefault_pinned = true\n\n[[window_rule]]\nmatch.app_id = \"^steam$\"\nblur = true\n"_s;
        put(u"config.toml"_s, before);
        const Setting output { u"output"_s, u"string"_s, { u"default_output"_s }, {}, {}, {}, false };
        const auto send = [&](const QString &screen) {
            auto file = CompositorFile::open(false, path(u"config.toml"_s));
            file->sendToasts({ output }, output, screen);
            return after(*file, u"config.toml"_s);
        };
        QCOMPARE(send(u"DP-1"_s).count(u"default_output = \"DP-1\""_s), 1);
        QCOMPARE(send(u"DP-2"_s).count(u"default_output"_s), 1);
        QCOMPARE(send({}), before);

        // Without a rule for them: a new one, that leaves with the choice.
        put(u"config.toml"_s, u"[layout]\ngap = 3\n"_s);
        QVERIFY(send(u"DP-1"_s).contains(u"match.title = [\n  \"^notificationtoasts_.+_desktop\",\n]\n\ndefault_output = \"DP-1\"\n"_s));
        QVERIFY(!send({}).contains(u"window_rule"_s));
    }

    void umbrielRules()
    {
        const QString first = u"# Terminal\n[[window_rule]]\nmatch.app_id = [\n  \"^underterm$\",\n]\n\nblur = true\nwindow_effect = \"x\"\n\n"_s;
        const QString second = u"[[window_rule]]\nopacity = 0.9\ndefault_floating_size_px = { width = 800, height = 600 }\n[window_rule.match]\ntitle = \"^A$\"\nis_floating = true\n"_s;
        put(u"config.toml"_s, first + second + u"\n[layout]\ngap = 3\n"_s);
        const QList<Setting> known { { u"blur"_s, u"bool"_s, { u"blur"_s }, {}, {}, {}, false }, { u"opacity"_s, u"float"_s, { u"opacity"_s }, {}, {}, {}, false },
            { u"size"_s, u"size"_s, { u"default_floating_size_px"_s }, {}, {}, {}, false } };
        auto file = CompositorFile::open(false, path(u"config.toml"_s));
        auto rules = file->rules(known);
        QCOMPARE(rules.size(), 2);
        QCOMPARE(rules[0].apps, QStringList(u"^underterm$"_s));
        QCOMPARE(rules[0].effects, QVariantMap({ { u"blur"_s, true } }));
        QCOMPARE(rules[0].hidden, 1);
        QVERIFY(rules[0].single && rules[1].single);
        QCOMPARE(rules[1].other.size(), 1);
        QCOMPARE(rules[1].titles, QStringList(u"^A$"_s));
        QCOMPARE(rules[1].effects.value(u"size"_s).toString(), u"800x600"_s);
        QCOMPARE(rules[1].hidden, 0);

        file->changeRule(0, { { known[0], QVariant() }, { known[1], 0.5 } });
        file->changeRule(1, { { known[2], u"100x200"_s } });
        file->matchRule(0, { u"^foot$"_s }, u"^T$"_s);
        file->addRule({ u"^nihility-center$"_s }, {}, { { known[0], true } });
        const QString text = after(*file, u"config.toml"_s);
        QVERIFY(text.startsWith(u"# Terminal\n[[window_rule]]\n"_s));
        QVERIFY(text.endsWith(u"[layout]\ngap = 3\n\n[[window_rule]]\nmatch.app_id = [\n  \"^nihility-center$\",\n]\n\nblur = true\n"_s));
        rules = CompositorFile::open(false, path(u"config.toml"_s))->rules(known);
        QCOMPARE(rules.size(), 3);
        QCOMPARE(rules[0].apps, QStringList(u"^foot$"_s));
        QCOMPARE(rules[0].titles, QStringList(u"^T$"_s));
        QCOMPARE(rules[0].effects, QVariantMap({ { u"opacity"_s, 0.5 } }));
        QCOMPARE(rules[0].hidden, 1);
        QCOMPARE(rules[1].effects.value(u"size"_s).toString(), u"100x200"_s);
        file->removeRule(1);
        file->removeRule(1);
        QCOMPARE(file->rules(known).size(), 1);
        QCOMPARE(file->get(one(u"layout.gap"_s, u"int"_s)).toInt(), 3);
        QVERIFY(!file->failed());
    }

    void umbrielShortcuts()
    {
        put(u"config.toml"_s, u"[include]\nfiles = [\"shell.toml\", \"themes/x.toml\"]\n[keybinds]\n\"Mod+Shift+A\" = { release = \"spawn menu\", repeat = false }\n\"Mod+Q\" = \"window-close\"\n"_s);
        put(u"shell.toml"_s, u"[keybinds]\n\"Mod+Q\" = \"nothing\"\n"_s);
        put(u"themes/x.toml"_s, u"[keybinds]\n\"Mod+G\" = \"overview-toggle\"\n"_s);
        auto file = CompositorFile::open(false, path(u"config.toml"_s));
        QCOMPARE(file->shortcuts().size(), 3);
        file->setShortcut(u"shift+mod+a"_s, u"other menu"_s, true);
        file->setShortcut(u"Mod+E"_s, u"files"_s, true);
        file->removeShortcut(u"Mod+Q"_s);
        file->removeShortcut(u"Mod+G"_s);
        QCOMPARE(after(*file, u"config.toml"_s),
            u"[include]\nfiles = [\"shell.toml\", \"themes/x.toml\"]\n[keybinds]\n\"Mod+Shift+A\" = { release = \"spawn other menu\", repeat = false }\n\"Mod+E\" = { action = \"spawn files\", repeat = false }\n\"Mod+G\" = \"unbind\"\n"_s);
        QCOMPARE(ConfigText::readText(path(u"shell.toml"_s)), u"[keybinds]\n"_s);
        QCOMPARE(file->shortcuts().size(), 2);
        QVERIFY(!file->failed());
        // A command in place of an action does not repeat. One in place of a command stays as it was.
        put(u"config.toml"_s, u"[keybinds]\n\"Mod+Q\" = { action = \"window-close\", locked = true }\n\"Mod+V\" = { action = \"spawn louder\", locked = true }\n"_s);
        file = CompositorFile::open(false, path(u"config.toml"_s));
        file->setShortcut(u"Mod+Q"_s, u"files"_s, true);
        file->setShortcut(u"Mod+V"_s, u"quieter"_s, true);
        QCOMPARE(after(*file, u"config.toml"_s), u"[keybinds]\n\"Mod+Q\" = { action = \"spawn files\", locked = true, repeat = false }\n\"Mod+V\" = { action = \"spawn quieter\", locked = true }\n"_s);
    }

    // A file is read while someone writes it: any part of it must do no harm.
    void cutFiles()
    {
        const QString toml = u"[a]\nb = { c = \"d\\u00e9\", \"e f\" = { g = [1, 2] } }\n[[window_rule]]\nmatch.app_id = [\n  \"^x$\",\n]\nh = \"\"\"\n\\\n  i\"\"\"\n"_s;
        const QString kdl = u"/* a */ b r#\"c\"# (d)e=1 \\\n f { g \"h\\n\"; /-i { j; } }\n"_s;
        QVERIFY(!(ConfigText::Toml(toml).lines().isEmpty()));
        for (qsizetype size = 0; size <= std::max(toml.size(), kdl.size()); ++size) {
            ConfigText::Toml one(toml.left(size));
            for (const ConfigText::Line &line : one.lines())
                QVERIFY(one.failed || (line.start < line.end && line.end <= size && (line.section || line.value < line.end)));
            ConfigText::Kdl other(kdl.left(size));
            for (const ConfigText::Node &node : other.nodes(0))
                QVERIFY(other.failed || (node.start < node.end && node.end <= size));
        }
        for (const QString &open : { u"a = ["_s, u"a = {"_s, u"[ a."_s, u"a = { a = "_s }) {
            put(u"config.toml"_s, open.repeated(20000));
            CompositorFile::open(false, path(u"config.toml"_s))->shortcuts();
            ConfigText::Toml::read(open.sliced(4).repeated(20000));
        }
        ConfigText::Kdl deep(u"a { "_s.repeated(20000));
        deep.nodes(0);
        QVERIFY(deep.failed);
    }

    void niriSettings()
    {
        put(u"config.kdl"_s, u"// Mine\ninput {\n    mouse {\n        accel-speed 0.2 // slow\n    }\n    /-touchpad { tap; }\n}\nlayout {\n    gaps 16\n    border {\n        off\n        width 4\n    }\n    default-column-width { fixed 800; }\n}\ninclude \"dms/colors.kdl\"\ninclude optional=true \"no.kdl\"\nwindow-rule {\n    match app-id=\"a\"\n    opacity 0.9\n}\n"_s);
        put(u"dms/colors.kdl"_s, u"layout {\n    border { active-color \"#111111\"; }\n}\n"_s);
        const QString root = path(u"config.kdl"_s);
        const Setting border = one(u"layout/border"_s, u"bool"_s, u"state"_s, false);
        const Setting blur { u"blur"_s, u"bool"_s, { u"blur"_s }, u"state"_s, {}, true, false };
        const Setting csd { u"csd"_s, u"bool"_s, { u"prefer-no-csd"_s }, u"flag"_s, {}, false, false };
        const Setting corner { u"corner"_s, u"float"_s, { u"geometry-corner-radius"_s }, u"corner"_s, {}, 0, false };
        const Setting width = one(u"layout/default-column-width/proportion"_s, u"float"_s, u"only"_s);

        auto file = CompositorFile::open(true, root);
        QCOMPARE(file->get(one(u"layout/gaps"_s, u"float"_s)).toDouble(), 16.);
        QCOMPARE(file->get(border).toBool(), false);
        QCOMPARE(file->get(blur).toBool(), true);
        QVERIFY(!file->get(width).isValid());
        file->set(one(u"layout/gaps"_s, u"float"_s), 8.5);
        file->set(one(u"input/mouse/accel-speed"_s, u"float"_s), -0.4);
        file->set(one(u"input/keyboard/xkb/layout"_s, u"string"_s), u"fr"_s);
        file->set(border, true);
        file->set(width, 0.6);
        file->set(csd, true);
        file->set(blur, false);
        file->set(corner, 12);
        const QString text = after(*file, u"config.kdl"_s);
        QVERIFY2(text.contains(u"accel-speed -0.4 // slow\n"_s) && text.contains(u"    /-touchpad { tap; }\n    keyboard {\n        xkb {\n            layout \"fr\"\n        }\n    }\n}\n"_s), qPrintable(text));
        QVERIFY2(text.contains(u"    gaps 8.5\n    border {\n        width 4\n    }\n    default-column-width { proportion 0.6; }\n}\n"_s), qPrintable(text));
        QVERIFY2(text.contains(u"window-rule {\n    geometry-corner-radius 12.0\n    clip-to-geometry true\n}\n\nwindow-rule {\n    match app-id=\"a\"\n"_s), qPrintable(text));

        file = CompositorFile::open(true, root);
        QCOMPARE(file->get(border).toBool(), true);
        QCOMPARE(file->get(blur).toBool(), false);
        QCOMPARE(file->get(csd).toBool(), true);
        QCOMPARE(file->get(corner).toDouble(), 12.);
        QCOMPARE(file->get(width).toDouble(), 0.6);
        file->set(border, false);
        file->set(blur, true);
        file->set(csd, false);
        file->set(corner, 4);
        QCOMPARE(file->get(border).toBool(), false);
        QCOMPARE(file->get(blur).toBool(), true);
        QCOMPARE(file->get(csd).toBool(), false);
        QCOMPARE(file->get(corner).toDouble(), 4.);
        QVERIFY(!file->failed());
    }

    // Niri 26: what a shortcut does can be inside "press" or "release".
    void niriRelease()
    {
        put(u"config.kdl"_s, u"binds {\n    Mod {\n        /- press { quit; }\n        release { toggle-overview; }\n    }\n    F9 {\n        press { spawn \"a\" \"on\"; }\n        release { spawn \"a\" \"off\"; }\n    }\n    F8 { release { }; }\n}\n"_s);
        auto file = CompositorFile::open(true, path(u"config.kdl"_s));
        QCOMPARE(file->shortcuts().size(), 3);
        QCOMPARE(file->shortcuts()[0].action, u"toggle-overview"_s);
        QVERIFY(file->shortcuts()[1].command && file->shortcuts()[1].action == "a on"_L1);
        file->setShortcut(u"Mod"_s, u"fuzzel"_s, true);
        file->setShortcut(u"F9"_s, u"close-window"_s, false);
        QCOMPARE(after(*file, u"config.kdl"_s), u"binds {\n    Mod { release { spawn-sh \"fuzzel\"; }; }\n    F9 { close-window; }\n    F8 { release { }; }\n}\n"_s);
    }

    void niriRest()
    {
        put(u"config.kdl"_s, u"spawn-at-startup \"bar\" \"--a b\"\nspawn-sh-at-startup \"x | y\"\nenvironment {\n    A \"1\"\n    B null\n}\n"
                             "window-rule {\n    match app-id=r#\"^a\\.b$\"#\n    opacity 0.9\n    background-effect { blur true; xray false; }\n    baba-is-float true\n}\n"
                             "window-rule {\n    match is-focused=true\n    match title=\"t\"\n    block-out-from \"screencast\"\n}\n"
                             "binds {\n    Mod+T hotkey-overlay-title=\"T\" { spawn \"foot\"; }\n    Mod+1 { focus-workspace 1; }\n    Mod+2 { focus-workspace 2; }\n}\n"_s);
        const QList<Setting> known { { u"blur"_s, u"bool"_s, { u"background-effect"_s, u"blur"_s }, {}, {}, {}, false }, { u"opacity"_s, u"float"_s, { u"opacity"_s }, {}, {}, {}, false },
            { u"hidden"_s, u"bool"_s, { u"block-out-from"_s }, {}, u"screencast"_s, {}, false }, { u"size"_s, u"size"_s, { u"size"_s }, {}, {}, {}, false } };
        auto file = CompositorFile::open(true, path(u"config.kdl"_s));
        QCOMPARE(file->startup(), QStringList({ u"bar '--a b'"_s, u"x | y"_s }));
        file->addStartup(u"z \"1\""_s);
        file->removeStartup(0);
        QCOMPARE(file->startup(), QStringList({ u"x | y"_s, u"z \"1\""_s }));
        QCOMPARE(file->environment(), (QMap<QString, QString> { { u"A"_s, u"1"_s } }));
        file->setEnvironment(u"A"_s, QString());
        file->setEnvironment(u"C"_s, u"3"_s);
        QCOMPARE(file->environment(), (QMap<QString, QString> { { u"C"_s, u"3"_s } }));

        auto rules = file->rules(known);
        QCOMPARE(rules.size(), 2);
        QCOMPARE(rules[0].apps, QStringList(u"^a\\.b$"_s));
        QCOMPARE(rules[0].effects, QVariantMap({ { u"blur"_s, true }, { u"opacity"_s, 0.9 } }));
        QCOMPARE(rules[0].hidden, 1);
        QVERIFY(rules[0].single && !rules[1].single);
        QCOMPARE(rules[1].effects, QVariantMap({ { u"hidden"_s, true } }));
        file->changeRule(0, { { known[0], false }, { known[1], QVariant() }, { known[3], u"800x600"_s } });
        file->changeRule(1, { { known[2], QVariant() }, { known[0], true } });
        file->matchRule(0, { u"^c\\.d$"_s }, {});
        file->addRule({ u"^e$"_s }, u"^f$"_s, { { known[0], true }, { known[2], true } });
        rules = file->rules(known);
        QCOMPARE(rules[0].apps, QStringList(u"^c\\.d$"_s));
        QCOMPARE(rules[0].effects, QVariantMap({ { u"blur"_s, false }, { u"size"_s, u"800x600"_s } }));
        QCOMPARE(rules[1].effects, QVariantMap({ { u"blur"_s, true } }));
        QCOMPARE(rules[2].effects, QVariantMap({ { u"blur"_s, true }, { u"hidden"_s, true } }));
        const QString text = after(*file, u"config.kdl"_s);
        QVERIFY2(text.contains(u"xray false;"_s) && text.contains(u"baba-is-float true"_s), qPrintable(text));

        QCOMPARE(file->shortcuts().size(), 3);
        QVERIFY(file->shortcuts()[0].command && file->shortcuts()[0].action == "foot"_L1);
        file->setShortcut(u"mod+t"_s, u"foot -e \"x\""_s, true);
        file->setShortcut(u"Mod+Q"_s, u"close-window"_s, false);
        file->removeShortcut(u"Mod+1"_s);
        file->setShortcut(u"Mod+2"_s, u"files"_s, true);
        file->removeRule(1);
        const QString last = after(*file, u"config.kdl"_s);
        QVERIFY2(last.endsWith(u"binds {\n    Mod+T { spawn-sh \"foot -e \\\"x\\\"\"; }\n    Mod+2 repeat=false { spawn-sh \"files\"; }\n    Mod+Q { close-window; }\n}\n\nwindow-rule {\n    match app-id=\"^e$\" title=\"^f$\"\n"
                                "    background-effect { blur true; }\n    block-out-from \"screencast\"\n}\n"_s), qPrintable(last));
        QVERIFY(!file->failed());
    }

    // One rule for several applications: the other conditions, the comments and the effects stay.
    void severalApplications()
    {
        const QStringList apps { u"^a$"_s, u"^b\\.c$"_s, u"^d$"_s };
        put(u"config.toml"_s, u"[[window_rule]]\nmatch.app_id = [\n  \"^a$\",\n]\nmatch.is_floating = true\nblur = true # soft\n"_s);
        auto file = CompositorFile::open(false, path(u"config.toml"_s));
        file->matchRule(0, apps, u"T"_s);
        file->addRule(apps, {}, { { { u"blur"_s, u"bool"_s, { u"blur"_s }, {}, {}, {}, false }, true } });
        const QString toml = after(*file, u"config.toml"_s);
        QVERIFY2(toml.startsWith(u"[[window_rule]]\nmatch.app_id = [\n  \"^a$\",\n  "_s) && toml.contains(u"match.is_floating = true\n"_s) && toml.contains(u"blur = true # soft\n"_s), qPrintable(toml));
        auto rules = CompositorFile::open(false, path(u"config.toml"_s))->rules({});
        QVERIFY(rules[0].apps == apps && rules[0].titles == QStringList(u"T"_s) && rules[0].other.size() == 1 && rules[1].apps == apps);

        const QString before = u"window-rule {\n    // mine\n    match app-id=\"^a$\" title=\"T\"\n    match app-id=\"^x$\" title=\"T\"\n    exclude title=\"no\"\n    opacity 0.9\n}\nwindow-rule {\n    match app-id=\"^a$\"\n    match title=\"T\"\n    opacity 0.9\n}\n"_s;
        put(u"config.kdl"_s, before);
        file = CompositorFile::open(true, path(u"config.kdl"_s));
        rules = file->rules({});
        QCOMPARE(rules[0].apps, QStringList({ u"^a$"_s, u"^x$"_s }));
        QCOMPARE(rules[0].titles, QStringList(u"T"_s));
        QVERIFY(!rules[1].single); // one or the other: not a list of applications
        file->matchRule(0, apps, u"T"_s);
        file->addRule(apps, {}, { { { u"opacity"_s, u"float"_s, { u"opacity"_s }, {}, {}, {}, false }, 0.5 } });
        const QString kdl = after(*file, u"config.kdl"_s);
        QVERIFY2(kdl.contains(u"    // mine\n    match app-id=\"^a$\" title=\"T\"\n    match app-id="_s) && kdl.contains(u"exclude title=\"no\"\n    opacity 0.9\n"_s), qPrintable(kdl));
        rules = CompositorFile::open(true, path(u"config.kdl"_s))->rules({});
        QVERIFY(rules.size() == 3 && rules[0].apps == apps && rules[0].titles == QStringList(u"T"_s) && rules[2].apps == apps && rules[2].single);
    }

    // A spring ignores the milliseconds: the speed is its stiffness.
    // A start or a shortcut left behind by an application that is gone.
    void programs()
    {
        for (const QString &good : { u"sh"_s, u"env A=1 sh -c true"_s, u"cd /nowhere"_s, u"nothing-like-this; sh"_s, u"~/nothing"_s, u""_s })
            QVERIFY2(canRun(good), qPrintable(good));
        for (const QString &gone : { u"nothing-like-this --silent"_s, u"A=1 nothing-like-this"_s, u"/nowhere/app"_s })
            QVERIFY2(!canRun(gone), qPrintable(gone));
    }

    void speed()
    {
        const auto at = [](const QString &event, const QString &kind, const QString &usual) { return Setting { kind, u"float"_s, { u"animation"_s, event, u"curve"_s }, kind, {}, usual, false }; };
        put(u"config.toml"_s, u"[animation]\nduration_ms = 300\ncurve = \"spring:0.85,140\"\n[animation.border]\ncurve = \"ease_out\"\n"_s);
        auto file = CompositorFile::open(false, path(u"config.toml"_s));
        const Setting open = at(u"windows_in"_s, u"speed"_s, u"spring:1,900"_s);
        const Setting border = at(u"border"_s, u"speed"_s, u"spring:1,900"_s);
        QVERIFY(file->get(open).toDouble() > 400);
        QCOMPARE(file->get(at(u"windows_in"_s, u"feel"_s, {})).toDouble(), 0.85);
        QCOMPARE(file->get(border).toInt(), 300);
        file->set(open, 200);
        file->set(border, 120);
        const QString text = after(*file, u"config.toml"_s);
        QVERIFY2(text.contains(u"curve = \"ease_out\"\nduration_ms = 120"_s) && text.contains(u"spring:0.85,"_s), qPrintable(text));
        file = CompositorFile::open(false, path(u"config.toml"_s));
        QVERIFY(std::abs(file->get(open).toDouble() - 200) < 3);
        QCOMPARE(file->get(border).toInt(), 120);
        file->set(at(u"windows_in"_s, u"feel"_s, {}), 0.65);
        QVERIFY(std::abs(file->get(open).toDouble() - 200) < 3); // as fast as before

        // Umbriel refuses milliseconds beside a spring: a change also cleans the ones that are already there.
        put(u"config.toml"_s, u"[animation]\nenabled = true\n[animation.workspaces]\nstyle = \"reveal\"\ncurve = \"spring:0.85,140\"\n[animation.layers]\ncurve = \"spring:0.85,140\"\nduration_ms = 300\n[animation.border]\ncurve = \"ease_out\"\nduration_ms = 120\n"_s);
        file = CompositorFile::open(false, path(u"config.toml"_s));
        file->set(at(u"dialogs"_s, u"speed"_s, {}), 400);
        file->set(at(u"dialogs"_s, u"feel"_s, {}), 0.65);
        const QString clean = after(*file, u"config.toml"_s);
        QVERIFY2(!clean.contains(u"reveal"_s) && clean.count(u"duration_ms"_s) == 1 && clean.contains(u"duration_ms = 120"_s) && clean.contains(u"[animation.dialogs]\ncurve = \"spring:0.65,"_s), qPrintable(clean));
    }
};

QTEST_GUILESS_MAIN(TestCompositor)
#include "compositor.moc"
