#include "../src/templates.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestTemplates : public QObject {
    Q_OBJECT

private slots:
    void words_data()
    {
        QTest::addColumn<QString>("noctalia");
        QTest::addColumn<QString>("matugen");
        const auto row = [](const char *name, const char *from, const char *to) { QTest::newRow(name) << QString::fromUtf8(from) << QString::fromUtf8(to); };
        row("color", "a {{colors.primary.default.hex}};", "a <@{ colors.primary.default.hex }@>;");
        row("list", "{{ colors.primary.dark.rgb_csv }}", "<@{ colors.primary.dark.red }@>,<@{ colors.primary.dark.green }@>,<@{ colors.primary.dark.blue }@>");
        row("darken", "{{ colors.primary.dark.hex | darken 7.5 }}", "<@{ colors.primary.dark.hex | lighten: -7.5 }@>");
        row("chain", "{{ colors.primary.dark.rgba | desaturate 5 | set_alpha: 0.5 }}", "<@{ colors.primary.dark.rgba | saturate: -5.0, \"hsl\" | set_alpha: 0.5 }@>");
        row("pipe in quotes", "{{ colors.primary.dark.hex | replace: '#', \"|\" }}", "<@{ colors.primary.dark.hex | replace: \"#\", \"|\" }@>");
        row("terminal", "{{ colors.terminal_bright_red.default.hex }}", "<@{ dank16.color9.default.rgb.hex }@>");
        row("useless", "{{ colors.primary.dark.hex | set_alpha 0.5 }}", "<@{ colors.primary.dark.hex }@>");
        row("turned", "{{ colors.terminal_normal_red.dark.hex | rotate_hue 30 }}", "<@{ dank16.color1.dark.rgb.hex | set_hue: <@{ dank16.color1.dark.rgb.hue }@> + 30.0 }@>");
        row("hover", "{{ colors.on_hover.default.hex }}", "<@{ colors.on_tertiary_container.default.hex }@>");
        row("tone", "{{ palettes.neutral.40.hex }}", "<@{ palettes.neutral._40.hex }@>");
        row("not ours", "{{ .Path }} {{ if .Root }} \\n", "{{ .Path }} {{ if .Root }} \\\\n");
        row("folder", "{{config_dir}}/a", "/here/a");
        row("known answer", "a\n<* if {{ config.shell.popup_borders }} *>\nb\n<* else *>\nc\n<* endif *>\nd", "a\nb\nd");
        row("mode", "<* if mode | replace: \"dark\", \"\" *>\n  a\n<* endif *>\n", "<@* if not <@{ is_dark_mode }@> *@><@{ \"\" }@>  a\n<@* endif *@>");
        row("loop", "<* for name, value in colors *>\n--{{name | replace: \"_\", \"-\"}}: {{value.default.rgb}}\n<* endfor *>",
            "<@* for name, value in colors *@>--<@{ name | replace: \"_\", \"-\" }@>: <@{ value.default.rgb }@>\n<@* endfor *@>");
    }
    void words()
    {
        QFETCH(QString, noctalia);
        QFETCH(QString, matugen);
        QStringList unknown;
        QCOMPARE(TemplateFile::forMatugen(noctalia, u"/here"_s, &unknown), matugen);
        QCOMPARE(unknown, QStringList());
    }
    void refused()
    {
        for (const auto text : { "{{ colors.nothing.default.hex }}", "{{ colors.primary.default.hex | sparkle 3 }}", "{{ config.bar.size }}", "<* for a in palettes.primary *><* endfor *>", "{{ palettes.primary.41.hex }}" }) {
            QStringList unknown;
            TemplateFile::forMatugen(QString::fromUtf8(text), u"/here"_s, &unknown);
            QVERIFY2(!unknown.isEmpty(), text);
        }
    }
    void clients()
    {
        QCOMPARE(TemplateFile::clientFolder(u"~/.config/vesktop/themes/a.css"_s), u"~/.config/vesktop"_s);
        QCOMPARE(TemplateFile::clientFolder(u"~/.vscode/extensions/a-1/themes/a.json"_s), u"~/.vscode"_s);
        QCOMPARE(TemplateFile::clientFolder(u"~/.var/app/a.b/config/Vencord/themes/a.css"_s), u"~/.var/app/a.b/config"_s);
        QCOMPARE(TemplateFile::clientFolder(u"~/.config/a/b.css"_s), QString());
    }
    // On, new colors, then off: what was there before is back.
    void there_and_back_data()
    {
        QTest::addColumn<QString>("shell");
        QTest::newRow("dms") << u"dms"_s;
        QTest::newRow("noctalia") << u"noctalia"_s;
    }
    void there_and_back()
    {
        QFETCH(QString, shell);
        QTemporaryDir home;
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home.filePath(u".config"_s).toUtf8());
        const auto write = [&](const QString &path, const QByteArray &data) {
            QDir().mkpath(QFileInfo(home.filePath(path)).path());
            QFile file(home.filePath(path));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(data);
        };
        const auto text = [&](const QString &path) {
            QFile file(home.filePath(path));
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("<none>");
        };
        write(u"src/it's/template.toml"_s, "");
        write(u"src/demo/template.toml"_s,
            "[catalog.demo]\nname = \"Demo\"\ncategory = \"chat\"\n[templates.demo]\ninput_path = \"a.css\"\n"
            "output_path = [\n \"$XDG_CONFIG_HOME/one/themes/a.css\",\n \"$XDG_CONFIG_HOME/two/themes/a.css\",\n \"$XDG_CONFIG_HOME/gone/themes/a.css\",\n]\n"
            "output_path_dynamic = 'echo \"$HOME/dyn a.css\"'\npost_hook = \"bash '{{ config_dir }}/apply.sh' {{ mode }}\"\nundo_hook = \"bash '{{ config_dir }}/apply.sh' undo\"\n");
        write(u"src/demo/a.css"_s, "a: {{ colors.primary.default.hex }}\n");
        write(u"src/demo/apply.sh"_s, "echo \"$1\" >> \"$HOME/ran\"\n");
        write(u".config/one/themes/a.css"_s, "mine\n");
        write(u".config/two/x"_s, "");
        const TemplateFile::App app = TemplateFile::read(home.filePath(u"src/demo"_s));
        QVERIFY(app.valid());
        QVERIFY(!TemplateFile::read(home.filePath(u"src/it's"_s)).valid());
        const Templates::Place place = Templates::place(shell);
        QCOMPARE(Templates::put(place, u"t-demo"_s, app), QString());
        const QString folder = u".config/"_s + (shell == "dms"_L1 ? u"matugen"_s : u"noctalia"_s) + u"/nihility/t-demo/"_s;
        const auto colors = [&](const QByteArray &data) {
            write(folder + u"nihility/out-demo"_s, data);
            QCOMPARE(QProcess::execute(u"bash"_s, { home.filePath(folder + u"nihility/hook-demo.sh"_s), u"dark"_s }), 0);
        };
        colors("a: 1\n");
        QTRY_COMPARE(text(u"ran"_s), "dark\n");
        colors("a: 1\n"); // the same: nothing runs
        colors("a: 2\n");
        QTRY_COMPARE(text(u"ran"_s), "dark\ndark\n");
        for (const auto &path : { u".config/one/themes/a.css"_s, u".config/two/themes/a.css"_s, u"dyn a.css"_s })
            QCOMPARE(text(path), "a: 2\n");
        QVERIFY(!QFileInfo::exists(home.filePath(u".config/gone"_s)));
        QCOMPARE(Templates::put(place, u"t-demo"_s, app), QString()); // again, for a new version
        QCOMPARE(Templates::remove(place, u"t-demo"_s), QString());
        QCOMPARE(text(u"ran"_s), "dark\ndark\nundo\n");
        QCOMPARE(text(u".config/one/themes/a.css"_s), "mine\n");
        QVERIFY(!QFileInfo::exists(home.filePath(folder)));
        QVERIFY(!QFileInfo::exists(place.file(u"t-demo"_s)));
        QCOMPARE(Templates::remove(place, u"../../one"_s), u"write"_s);
        QVERIFY(QFileInfo::exists(home.filePath(u".config/one/themes/a.css"_s)));
    }
    // The list of Noctalia is asked to the shell, and only one name of it changes.
    void native()
    {
        QTemporaryDir home;
        const QByteArray path = qgetenv("PATH");
        qputenv("STORE", home.path().toUtf8());
        qputenv("PATH", home.path().toUtf8() + ':' + path);
        QVERIFY(!Templates::chosen()); // not there
        QFile fake(home.filePath(u"noctalia"_s));
        QVERIFY(fake.open(QIODevice::WriteOnly));
        fake.write("#!/usr/bin/env bash\n[ ! -e \"$STORE/closed\" ] || { echo 'error: noctalia is not running' >&2; exit 1; }\nf=\"$STORE/$3\"\ncase $2 in\n"
                   "config-get) [ -e \"$f\" ] || { echo \"error: path not found: $3\"; exit 1; }; cat \"$f\";;\nconfig-set) echo \"$4\" > \"$f\"; echo ok;;\nesac\n");
        fake.close();
        fake.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QCOMPARE(Templates::chosen(), QStringList());
        QCOMPARE(Templates::choose(u"gimp"_s, true), QString());
        QCOMPARE(Templates::choose(u"steam"_s, true), QString());
        QCOMPARE(Templates::choose(u"steam"_s, true), QString());
        QCOMPARE(Templates::chosen(), QStringList({ u"gimp"_s, u"steam"_s }));
        QCOMPARE(Templates::choose(u"gimp"_s, false), QString());
        QCOMPARE(Templates::chosen(), QStringList { u"steam"_s });
        // All turned off in its settings: only the new one starts.
        QProcess::execute(u"noctalia"_s, { u"msg"_s, u"config-set"_s, u"theme.templates.enable_community_templates"_s, u"false"_s });
        QCOMPARE(Templates::chosen(), QStringList());
        QCOMPARE(Templates::choose(u"gimp"_s, true), QString());
        QCOMPARE(Templates::chosen(), QStringList { u"gimp"_s });
        QFile closed(home.filePath(u"closed"_s));
        QVERIFY(closed.open(QIODevice::WriteOnly));
        QCOMPARE(Templates::choose(u"steam"_s, true), u"closed"_s);
        qputenv("PATH", path);
    }
    // Every template of a folder, for real: HOME=/an/empty/one TEMPLATES=folder TEMPLATES_FOR=dms test-templates all
    void all()
    {
        const QString from = qEnvironmentVariable("TEMPLATES");
        if (from.isEmpty())
            QSKIP("no folder of templates");
        const Templates::Place place = Templates::place(qEnvironmentVariable("TEMPLATES_FOR", u"dms"_s));
        for (const QString &name : QDir(from).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const TemplateFile::App app = TemplateFile::read(from + u'/' + name);
            const QString problem = app.valid() ? Templates::put(place, name, app) : u"not read"_s;
            if (!problem.isEmpty())
                qWarning() << "LEFT OUT" << name << problem;
        }
    }
};

QTEST_GUILESS_MAIN(TestTemplates)
#include "templates.moc"
