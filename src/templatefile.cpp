#include "templatefile.h"

#include "configtext.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

using namespace Qt::StringLiterals;

namespace TemplateFile {

namespace {

// Signs that no template uses, so the rest of the file can hold any "{{" and "<*" of its own.
const QString openWord = u"<@{ "_s;
const QString closeWord = u" }@>"_s;
const QString openBlock = u"<@* "_s;
const QString closeBlock = u" *@>"_s;

struct Folder {
    QLatin1StringView name;
    QLatin1StringView usual; // in the home
};
constexpr Folder folders[] { { "XDG_CONFIG_HOME"_L1, ".config"_L1 }, { "XDG_DATA_HOME"_L1, ".local/share"_L1 }, { "XDG_STATE_HOME"_L1, ".local/state"_L1 }, { "XDG_CACHE_HOME"_L1, ".cache"_L1 } };

QStringList texts(const QVariant &value)
{
    return value.typeId() == QMetaType::QVariantList ? value.toStringList() : value.toString().isEmpty() ? QStringList() : QStringList { value.toString() };
}

QString quote(QString text)
{
    return u'\'' + text.replace(u'\'', "'\\''"_L1) + u'\'';
}

// The same path for a shell script, found again when the home changes.
QString shellPath(const QString &path)
{
    if (path.isEmpty())
        return u"''"_s;
    if (path == "~"_L1 || path.startsWith("~/"_L1))
        return u"\"$HOME\""_s + quote(path.mid(1));
    for (const Folder &folder : folders)
        if (path.startsWith(u'$' + folder.name))
            return u"\"${"_s + folder.name + u":-$HOME/"_s + folder.usual + u"}\""_s + quote(path.mid(folder.name.size() + 1));
    return path.startsWith(u'/') ? quote(path) : u"\"$PWD\""_s + quote(u'/' + path);
}

// Cuts at a sign, but not between quotes.
QStringList cut(const QString &text, QChar sign)
{
    QStringList parts { QString() };
    QChar inside;
    for (const QChar letter : text) {
        if (inside.isNull() && letter == sign) {
            parts << QString();
            continue;
        }
        if (letter == inside)
            inside = QChar();
        else if (inside.isNull() && (letter == u'"' || letter == u'\''))
            inside = letter;
        parts.last() += letter;
    }
    for (QString &part : parts)
        part = part.trimmed();
    return parts;
}

bool quoted(const QString &text)
{
    return text.size() > 1 && (text[0] == u'"' || text[0] == u'\'') && text.back() == text[0];
}

QString doubled(const QString &text)
{
    QString inside = text.mid(1, text.size() - 2);
    if (text[0] == u'\'')
        inside.replace(u'\\', "\\\\"_L1).replace(u'"', "\\\""_L1);
    return u'"' + inside + u'"';
}

class Writer {
public:
    Writer(const QString &folder, QStringList *unknown)
        : m_folder(folder)
        , m_unknown(unknown)
    {
    }

    QString write(const QString &text)
    {
        // The same two shapes as Noctalia. What it does not know is left as it is: other programs use braces too.
        static const QRegularExpression piece(u"<\\*([\\s\\S]*?)\\*>|\\{\\{([^}\\n]+?)\\}\\}"_s);
        qsizetype at = 0;
        for (auto it = piece.globalMatch(text); it.hasNext();) {
            const QRegularExpressionMatch match = it.next();
            raw(text.sliced(at, match.capturedStart() - at));
            at = match.capturedEnd();
            if (match.hasCaptured(2)) {
                const QString word = match.captured(2).trimmed();
                const QString written = expression(word);
                if (written.isNull())
                    raw(match.captured());
                else
                    put(written);
                continue;
            }
            // A line that only holds a block does not stay.
            const qsizetype start = match.capturedStart() > 0 ? text.lastIndexOf(u'\n', match.capturedStart() - 1) + 1 : 0;
            qsizetype end = text.indexOf(u'\n', at);
            if (end < 0)
                end = text.size();
            const bool alone = QStringView(text).sliced(start, match.capturedStart() - start).trimmed().isEmpty() && QStringView(text).sliced(at, end - at).trimmed().isEmpty();
            if (alone && shown())
                m_out.chop(match.capturedStart() - start);
            block(match.captured(1).trimmed());
            if (alone)
                at = std::min(end + 1, text.size());
        }
        raw(text.sliced(at));
        return m_out;
    }

private:
    struct Frame {
        bool fixed = false; // the answer is known: only one side stays
        bool shown = true;
        QStringList names; // of a loop
    };

    void fail(const QString &what)
    {
        if (m_unknown && !m_unknown->contains(what))
            *m_unknown << what;
    }
    bool shown() const
    {
        return std::ranges::all_of(m_frames, [](const Frame &frame) { return frame.shown; });
    }
    void put(const QString &text)
    {
        if (shown())
            m_out += text;
    }
    void raw(QString text) { put(text.replace(u'\\', "\\\\"_L1)); }
    bool loops(const QString &name) const
    {
        return name == "loop"_L1 ? std::ranges::any_of(m_frames, [](const Frame &frame) { return !frame.names.isEmpty(); })
                                 : std::ranges::any_of(m_frames, [&](const Frame &frame) { return frame.names.contains(name); });
    }

    void block(const QString &text)
    {
        static const QRegularExpression loop(u"^for\\s+(\\w+)(?:\\s*,\\s*(\\w+))?\\s+in\\s+(.+)$"_s);
        static const QRegularExpression condition(u"^if\\s+(not\\s+)?(?:\\{\\{)?\\s*(.+?)\\s*(?:\\}\\})?$"_s);
        // matugen eats the spaces that follow these blocks: an empty word stops it.
        const QString guard = openWord + u"\"\""_s + closeWord;
        if (text == "endfor"_L1 || text == "endif"_L1) {
            if (m_frames.isEmpty()) {
                fail(text);
                return;
            }
            const Frame frame = m_frames.takeLast();
            if (!frame.fixed)
                put(openBlock + text + closeBlock);
        } else if (text == "else"_L1) {
            if (m_frames.isEmpty())
                fail(text);
            else if (m_frames.last().fixed)
                m_frames.last().shown = !m_frames.last().shown;
            else
                put(openBlock + text + closeBlock + guard);
        } else if (const QRegularExpressionMatch match = loop.match(text); match.hasMatch()) {
            const QString over = match.captured(3).trimmed();
            static const QRegularExpression range(u"^-?\\d+\\.\\.-?\\d+$"_s);
            // The names of a range are always "i" there.
            if (over != "colors"_L1 && !(range.match(over).hasMatch() && match.captured(1) == "i"_L1))
                fail(text);
            put(openBlock + text + closeBlock);
            m_frames << Frame { false, true, { match.captured(1), match.captured(2) } };
            m_frames.last().names.removeAll(QString());
        } else if (const QRegularExpressionMatch match = condition.match(text); match.hasMatch()) {
            bool no = match.hasCaptured(1) && !match.captured(1).isEmpty();
            QString word = match.captured(2);
            static const QRegularExpression mode(u"^mode\\s*\\|\\s*replace\\s*:\\s*[\"'](dark|light)[\"']\\s*,\\s*(\"\"|'')$"_s);
            if (const QString known = setting(word); !known.isNull()) {
                m_frames << Frame { true, (known != "false"_L1 && known != "0"_L1 && !known.isEmpty()) != no, {} };
                return;
            }
            // "Without this word, is there something left?"
            if (const QRegularExpressionMatch which = mode.match(word); which.hasMatch()) {
                no = no != (which.captured(1) == "dark"_L1);
                word = u"is_dark_mode"_s;
            } else if (!(word == "loop.first"_L1 || word == "loop.last"_L1) || !loops(u"loop"_s))
                fail(text);
            put(openBlock + (no ? u"if not "_s : u"if "_s) + openWord + word + closeWord + closeBlock + guard);
            m_frames << Frame {};
        } else
            fail(text);
    }

    // The settings of Noctalia, as they are when nobody touched them.
    static QString setting(const QString &word)
    {
        static const QMap<QString, QString> usual { { u"config.shell.font_family"_s, u"sans-serif"_s }, { u"config.shell.corner_radius_scale"_s, u"1"_s }, { u"config.shell.popup_borders"_s, u"true"_s } };
        return usual.value(word);
    }

    // Null when it is not for the shell.
    QString expression(const QString &text)
    {
        QStringList filters = cut(text, u'|');
        const QString word = filters.takeFirst();
        if (word == "config_dir"_L1)
            return QString(m_folder).replace(u'\\', "\\\\"_L1);
        if (word.startsWith("config."_L1)) {
            if (setting(word).isNull())
                fail(word);
            return setting(word);
        }
        QStringList path = word.split(u'.');
        const QString first = path.first();
        if (first == "colors"_L1 || first == "palettes"_L1) {
            if (path.size() != 4) {
                fail(word);
                return {};
            }
            if (first == "colors"_L1)
                path = color(path);
            else {
                static const QStringList tones { u"0"_s, u"5"_s, u"10"_s, u"15"_s, u"20"_s, u"25"_s, u"30"_s, u"35"_s, u"40"_s, u"50"_s, u"60"_s, u"70"_s, u"80"_s, u"90"_s, u"95"_s, u"98"_s, u"99"_s, u"100"_s };
                path[2].remove(u'_');
                if (!tones.contains(path[2]))
                    fail(word);
                path[2].prepend(u'_');
            }
        } else if (first == "closest_color"_L1)
            fail(word);
        else if (!(path.size() == 1 && (first == "mode"_L1 || first == "image"_L1)) && !loops(first) && !quoted(word))
            return {};
        const bool numbers = path.size() > 1 && path.last() == "rgb_csv"_L1;
        QStringList words;
        for (const QString &part : numbers ? QStringList { u"red"_s, u"green"_s, u"blue"_s } : QStringList { path.last() }) {
            path.last() = part;
            const QString value = quoted(word) ? doubled(word) : path.join(u'.');
            words << openWord + value + filtered(value, filters) + closeWord;
        }
        return words.join(u',');
    }

    QStringList color(QStringList path)
    {
        static const QMap<QString, QString> same { { u"hover"_s, u"tertiary_container"_s }, { u"on_hover"_s, u"on_tertiary_container"_s },
            { u"terminal_background"_s, u"background"_s }, { u"terminal_foreground"_s, u"on_surface"_s }, { u"terminal_cursor"_s, u"primary"_s },
            { u"terminal_cursor_text"_s, u"on_primary"_s }, { u"terminal_selection_bg"_s, u"secondary_fixed_dim"_s }, { u"terminal_selection_fg"_s, u"on_secondary"_s } };
        static const QStringList terminal { u"black"_s, u"red"_s, u"green"_s, u"yellow"_s, u"blue"_s, u"magenta"_s, u"cyan"_s, u"white"_s };
        static const QStringList known = u"primary on_primary primary_container on_primary_container primary_fixed primary_fixed_dim on_primary_fixed on_primary_fixed_variant "
                                         "secondary on_secondary secondary_container on_secondary_container secondary_fixed secondary_fixed_dim on_secondary_fixed on_secondary_fixed_variant "
                                         "tertiary on_tertiary tertiary_container on_tertiary_container tertiary_fixed tertiary_fixed_dim on_tertiary_fixed on_tertiary_fixed_variant "
                                         "error on_error error_container on_error_container surface on_surface surface_variant on_surface_variant surface_dim surface_bright "
                                         "surface_container_lowest surface_container_low surface_container surface_container_high surface_container_highest surface_tint "
                                         "outline outline_variant shadow scrim inverse_surface inverse_on_surface inverse_primary background on_background source_color"_s.split(u' ');
        path[1] = same.value(path[1], path[1]);
        // The colors of the terminals come from DankMaterialShell, not from matugen. They are texts: "rgb" is the one that
        // matugen reads as a color, with all its formats.
        static const QRegularExpression ansi(u"^terminal_(normal|bright)_(\\w+)$"_s);
        if (const QRegularExpressionMatch match = ansi.match(path[1]); match.hasMatch() && terminal.contains(match.captured(2))) {
            path[0] = u"dank16"_s;
            path[1] = u"color%1"_s.arg(terminal.indexOf(match.captured(2)) + (match.captured(1) == "bright"_L1 ? 8 : 0));
            path.insert(3, u"rgb"_s);
        } else if (!known.contains(path[1]))
            fail(path.join(u'.'));
        return path;
    }

    QString filtered(const QString &value, const QStringList &filters)
    {
        static const QSet<QString> numbers { u"set_alpha"_s, u"set_lightness"_s, u"set_hue"_s, u"set_saturation"_s, u"set_red"_s, u"set_green"_s, u"set_blue"_s, u"lighten"_s, u"auto_lightness"_s };
        static const QSet<QString> plain { u"grayscale"_s, u"invert"_s, u"to_color"_s, u"lower_case"_s, u"camel_case"_s, u"pascal_case"_s, u"snake_case"_s, u"kebab_case"_s };
        static const QRegularExpression shape(u"^(\\w+)\\s*:?\\s*(.*)$"_s);
        static const QRegularExpression amount(u"^[+-]?(\\d+(\\.\\d*)?|\\.\\d+)$"_s);
        QString out;
        bool hsl = false; // matugen loses the color when it lightens one of these
        for (const QString &filter : filters) {
            const QRegularExpressionMatch match = shape.match(filter);
            QString name = match.captured(1);
            QStringList values = cut(match.captured(2), u',');
            const bool number = amount.match(values.first()).hasMatch();
            const double much = values.first().toDouble();
            // Noctalia ignores it there, matugen refuses it.
            if (name == "set_alpha"_L1 && number && !value.endsWith(".rgba"_L1) && !value.endsWith(".hsla"_L1) && !value.endsWith(".alpha"_L1))
                continue;
            if (numbers.contains(name) && number)
                values = { ConfigText::number(much) };
            else if (name == "darken"_L1 && number) {
                name = u"lighten"_s;
                values = { ConfigText::number(-much) };
            } else if ((name == "saturate"_L1 || name == "desaturate"_L1) && number) {
                values = { ConfigText::number(name == "saturate"_L1 ? much : -much), u"\"hsl\""_s };
                name = u"saturate"_s;
            } else if (name == "rotate_hue"_L1 && number && out.isEmpty() && value.contains(u'.')) {
                // Not there: the hue of the same color, plus the angle.
                name = u"set_hue"_s;
                values = { openWord + value.section(u'.', 0, -2) + u".hue"_s + closeWord + (much < 0 ? u" - "_s : u" + "_s) + ConfigText::number(std::abs(much)) };
            } else if (name == "replace"_L1 && values.size() == 2 && quoted(values[0]) && quoted(values[1]))
                values = { doubled(values[0]), doubled(values[1]) };
            else if ((name == "blend"_L1 || name == "harmonize"_L1) && quoted(values[0])) {
                values[0] = openWord + doubled(values[0]) + u" | to_color"_s + closeWord;
                if (name == "blend"_L1 && values.size() < 2)
                    values << u"1.0"_s;
            } else if (plain.contains(name))
                values.clear();
            else
                fail(filter);
            if (hsl && (name == "lighten"_L1))
                fail(filters.join(u" | "_s));
            if (name == "set_hue"_L1 || name == "set_saturation"_L1 || name == "set_lightness"_L1)
                hsl = true;
            out += u" | "_s + name + (values.isEmpty() ? QString() : u": "_s + values.join(u", "_s));
        }
        return out;
    }

    const QString m_folder;
    QStringList *m_unknown;
    QString m_out;
    QList<Frame> m_frames;
};

QString hookFile(const App &app, const Entry &entry, const QString &target, const QStringList &gates)
{
    // {{ mode }} is only known when the colors change.
    const auto command = [&](QString text) {
        static const QRegularExpression folder(u"\\{\\{\\s*config_dir\\s*\\}\\}"_s);
        static const QRegularExpression mode(u"\\{\\{\\s*mode\\s*\\}\\}"_s);
        // Some name the folder where Noctalia keeps this template.
        static const QString cache = u"(\\$\\{XDG_STATE_HOME:-\\$HOME/\\.local/state\\}|\\$XDG_STATE_HOME|~/\\.local/state)/noctalia/community-templates/"_s;
        text.replace(QRegularExpression(cache + QRegularExpression::escape(app.id)), target);
        return quote(text.replace(folder, target).replace(mode, u"@MODE@"_s));
    };
    QString text = u"#!/usr/bin/env bash\n"
                   "# Written by Nihility Customisation. Puts the new colors in place, then runs the commands of the template.\n"
                   "# Nothing runs when the colors are the same.\n"
                   "cd \"$(dirname \"$0\")/..\" || exit 1\n"
                   "mode=$1 made=nihility/out-%1 fresh=nihility/fresh-%1 found= changed=\n"
                   "run() { bash -c \"${1//@MODE@/$mode}\"; }\n"
                   "\n"
                   "# What must exist, then the file. The old one is kept once, for the day the template is turned off.\n"
                   "place() {\n"
                   "  [ -z \"$1\" ] || [ -e \"$1\" ] || return 0\n"
                   "  found=1\n"
                   "  cmp -s \"$made\" \"$2\" && return 0\n"
                   "  if ! grep -qxF -- \"$2\" nihility/known 2>/dev/null; then\n"
                   "    [ ! -e \"$2\" ] || cp -L -- \"$2\" \"nihility/before-$(cat nihility/known 2>/dev/null | wc -l)\" || return 1\n"
                   "    printf '%s\\n' \"$2\" >> nihility/known\n"
                   "  fi\n"
                   "  mkdir -p -- \"$(dirname -- \"$2\")\" && cp -- \"$made\" \"$2\" && changed=1\n"
                   "}\n"
                   "\n"
                   "[ -s \"$made\" ] || exit 0\n"
                   "exec 8> nihility/files.lock\n"
                   "flock 8\n"_s.replace("%1"_L1, entry.name);
    if (!entry.needs.isEmpty())
        text += u"[ -e "_s + shellPath(entry.needs) + u" ] || exit 0\n"_s;
    if (!entry.before.isEmpty())
        text += u"run "_s + command(entry.before) + u" 8>&-\n"_s;
    for (qsizetype i = 0; i < entry.outputs.size(); ++i)
        text += u"place "_s + shellPath(gates[i]) + u' ' + shellPath(entry.outputs[i]) + u'\n';
    if (!entry.place.isEmpty())
        text += u"while IFS= read -r line; do\n"
                "  case $line in '' | '#'*) ;; '~/'*) place '' \"$HOME/${line#??}\" ;; *) place '' \"$line\" ;; esac\n"
                "done < <(run "_s + command(entry.place) + u" 8>&-)\n"_s;
    text += u"exec 8>&-\n"_s;
    if (!entry.after.trimmed().isEmpty())
        text += u"[ -n \"$found\" ] || exit 0\n"
                "[ -n \"$changed\" ] || [ -e \"$fresh\" ] || exit 0\n"
                "rm -f \"$fresh\"\n"
                "# One at a time, without making the shell wait.\n"
                "(\n"
                "  exec 9> nihility/hooks.lock\n"
                "  flock 9\n"
                "  run "_s + command(entry.after) + u" 9>&-\n"
                ") > nihility/log-"_s + entry.name + u" 2>&1 < /dev/null &\n"_s;
    return text;
}

} // namespace

QStringList App::commands() const
{
    QStringList list;
    for (const Entry &entry : entries)
        for (const QString &command : { entry.before, entry.place, entry.after })
            if (!command.trimmed().isEmpty() && !list.contains(command))
                list << command;
    return list;
}

App read(const QString &folder)
{
    App app;
    const QString text = ConfigText::readText(folder + u"/template.toml"_s);
    ConfigText::Toml toml(text);
    const QList<ConfigText::Line> lines = toml.lines();
    static const QRegularExpression safe(u"^[A-Za-z0-9_][A-Za-z0-9._-]*$"_s);
    const QString id = QFileInfo(folder).fileName();
    if (text.isEmpty() || toml.failed || !safe.match(id).hasMatch())
        return app;
    const auto inside = [](const QString &path) { return !path.startsWith(u'/') && !path.split(u'/').contains(".."_L1); };
    bool sound = true;
    for (const ConfigText::Line &line : lines) {
        if (line.section || line.inside || line.path.size() != 3)
            continue;
        const QVariant value = ConfigText::Toml::read(text.mid(line.value, line.end - line.value));
        const QString key = line.path[2];
        if (line.path[0] == "catalog"_L1) {
            if (key == "name"_L1)
                app.name = value.toString();
            else if (key == "category"_L1)
                app.category = value.toString();
        } else if (line.path[0] == "templates"_L1) {
            if (app.entries.isEmpty() || app.entries.last().name != line.path[1]) {
                app.entries << Entry {};
                app.entries.last().name = line.path[1];
                sound = sound && safe.match(line.path[1]).hasMatch();
            }
            Entry &entry = app.entries.last();
            if (key == "input_path"_L1)
                entry.input = value.toString();
            else if (key == "input_path_modes"_L1) {
                entry.dark = value.toMap()[u"dark"_s].toString();
                entry.light = value.toMap()[u"light"_s].toString();
            } else if (key == "output_path"_L1)
                entry.outputs = texts(value);
            else if (key == "output_path_dynamic"_L1)
                entry.place = value.toString();
            else if (key == "pre_hook"_L1)
                entry.before = value.toString();
            else if (key == "post_hook"_L1)
                entry.after = value.toString();
            else if (key == "undo_hook"_L1)
                entry.undo = value.toString();
            else if (key == "requires_path"_L1)
                entry.needs = value.toString();
            else if (key == "index"_L1)
                entry.index = value.toInt();
            else if (key == "gtk_extension"_L1 || key == "post_action"_L1 || key == "input_path_dynamic"_L1 || key == "compare_to"_L1)
                entry.action = key;
        }
    }
    for (const Entry &entry : std::as_const(app.entries))
        for (const QString &input : entry.dark.isEmpty() ? QStringList { entry.input } : QStringList { entry.dark, entry.light })
            sound = sound && inside(input) && (QFileInfo(folder + u'/' + input).isFile() || entry.action == "input_path_dynamic"_L1);
    if (!sound)
        return {};
    app.id = id;
    app.folder = folder;
    if (app.name.isEmpty())
        app.name = id;
    return app;
}

QString resolve(const QString &path, const QString &folder)
{
    if (path == "~"_L1 || path.startsWith("~/"_L1))
        return QDir::homePath() + path.mid(1);
    for (const Folder &one : folders)
        if (path.startsWith(u'$' + one.name)) {
            const QString place = qEnvironmentVariable(one.name.data());
            return (place.isEmpty() ? QDir::homePath() + u'/' + one.usual : place) + path.mid(one.name.size() + 1);
        }
    return path.startsWith(u'/') ? path : folder + u'/' + path;
}

// The same places as Noctalia: the folder above "themes" or "extensions", or the one of a Flatpak.
QString clientFolder(const QString &output)
{
    static const QRegularExpression flatpak(u"^(.*/\\.var/app/[^/]+/config)/.+/"_s);
    if (const QRegularExpressionMatch match = flatpak.match(output); match.hasMatch())
        return match.captured(1);
    static const QRegularExpression extension(u"^(.+)/extensions/([^/]+/)?themes/"_s);
    if (const QRegularExpressionMatch match = extension.match(output); match.hasMatch())
        return match.captured(1);
    static const QRegularExpression themes(u"^(.+)/themes/"_s);
    return themes.match(output).captured(1);
}

QString forMatugen(const QString &text, const QString &folder, QStringList *unknown)
{
    return Writer(folder, unknown).write(text);
}

QMap<QString, QByteArray> build(const App &app, const QString &key, const QString &target, bool matugen, QStringList *unknown)
{
    QMap<QString, QByteArray> files;
    // The scripts read the files that are next to them. Pictures and explanations are not needed.
    static const QRegularExpression useless(u"^(README.*|\\.git.*|template\\.toml|screenshots/.*|.*\\.(png|jpe?g|webp|gif))$"_s);
    for (QDirIterator it(app.folder, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories); it.hasNext();) {
        const QString path = it.next().mid(app.folder.size() + 1);
        QFile file(it.filePath());
        if (!useless.match(path).hasMatch() && file.open(QIODevice::ReadOnly))
            files[path] = file.readAll();
    }

    // The programs that a template is made for are not all there.
    QMap<QString, QSet<QString>> clients;
    for (const Entry &entry : app.entries)
        for (const QString &output : entry.outputs)
            if (const QString folder = clientFolder(output); !folder.isEmpty())
                clients[entry.input] << folder;

    // Paths that still work when the name of the person changes.
    const QString home = QDir::homePath() + u'/';
    const QString near = target.startsWith(home) ? u"~/"_s + target.mid(home.size()) : target;
    QString table = u"# Written by Nihility Customisation, for "_s + QString(app.name).remove(u'\n') + u". Turn it off there: this file and its folder leave together.\n"_s;
    for (const Entry &entry : app.entries) {
        if (!entry.action.isEmpty()) {
            if (unknown)
                *unknown << entry.action;
            continue;
        }
        const auto input = [&](const QString &path) {
            const QString place = u"nihility/in-"_s + QString(path).replace(u'/', u'-');
            const QString text = QString::fromUtf8(files.value(path));
            if (matugen)
                files[place] = forMatugen(text, target, unknown).toUtf8();
            else {
                static const QRegularExpression folder(u"\\{\\{\\s*config_dir\\s*\\}\\}"_s);
                files[place] = QString(text).replace(folder, target).toUtf8();
            }
            return ConfigText::quoted(near + u'/' + place);
        };
        table += (matugen ? u"\n[templates.\""_s : u"\n[theme.templates.user.\""_s) + key + u'.' + entry.name + u"\"]\n"_s;
        if (entry.dark.isEmpty())
            table += u"input_path = "_s + input(entry.input) + u'\n';
        else {
            const QString dark = input(entry.dark);
            // matugen wants "input_path" even when it does not use it.
            table += (matugen ? u"input_path = "_s + dark + u'\n' : QString()) + u"input_path_modes = { dark = "_s + dark + u", light = "_s + input(entry.light) + u" }\n"_s;
        }
        table += u"output_path = "_s + ConfigText::quoted(near + u"/nihility/out-"_s + entry.name) + u'\n';
        QStringList gates;
        for (const QString &output : entry.outputs)
            gates << (entry.needs.isEmpty() && clients[entry.input].size() > 1 ? clientFolder(output) : QString());
        files[u"nihility/hook-"_s + entry.name + u".sh"_s] = hookFile(app, entry, target, gates).toUtf8();
        const QString script = near.startsWith("~/"_L1) ? u"\"$HOME\""_s + quote(near.mid(1) + u"/nihility/hook-"_s + entry.name + u".sh"_s) : quote(near + u"/nihility/hook-"_s + entry.name + u".sh"_s);
        table += u"post_hook = "_s + ConfigText::quoted(u"bash "_s + script + u" {{mode}}"_s) + u'\n';
        if (entry.index != 0)
            table += u"index = %1\n"_s.arg(entry.index);
        if (matugen)
            table += u"expr_prefix = '%1'\nexpr_postfix = '%2'\nblock_prefix = '%3'\nblock_postfix = '%4'\n"_s.arg(openWord.trimmed(), closeWord.trimmed(), openBlock.trimmed(), closeBlock.trimmed());
        files[u"nihility/fresh-"_s + entry.name] = {};
    }
    files[QString()] = table.toUtf8();
    return files;
}

QStringList outputs(const QString &text, const QString &folder)
{
    QStringList list;
    ConfigText::Toml toml(text);
    for (const ConfigText::Line &line : toml.lines())
        if (!line.section && !line.inside && line.path.size() > 2 && line.path.contains("templates"_L1) && line.path.last() == "output_path"_L1)
            for (const QString &output : texts(ConfigText::Toml::read(text.mid(line.value, line.end - line.value))))
                list << QDir::cleanPath(resolve(output, folder));
    return list;
}

} // namespace TemplateFile
