#include "compositorfile.h"

#include <cmath>

#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>

using namespace Qt::StringLiterals;
using namespace ConfigText;

QString CompositorFile::text(const QString &path)
{
    if (!m_texts.contains(path)) {
        // Without a file, the session uses the settings of the system: the new file starts from them.
        m_texts[path] = path == m_root && !QFileInfo::exists(path) ? seed(m_root.endsWith(".kdl"_L1)) : readText(path);
        if (m_texts[path].isNull())
            m_texts[path] = u""_s;
    }
    return m_texts[path];
}

void CompositorFile::put(const QString &path, const QString &text)
{
    if (this->text(path) == text)
        return;
    m_texts[path] = text;
    m_changed[path] = text;
}

bool CompositorFile::generated(const QString &path) const
{
    static const QRegularExpression made(u"/(themes|dms)/|/(noctalia|matugen)[^/]*$"_s);
    return path != m_root && made.match(path).hasMatch();
}

void CompositorFile::cut(QString *text, qsizetype from, qsizetype to)
{
    const qsizetype start = from > 0 ? text->lastIndexOf(u'\n', from - 1) + 1 : 0;
    qsizetype end = text->indexOf(u'\n', to);
    end = end < 0 ? text->size() : end;
    QString rest = text->mid(start, from - start) + text->mid(to, end - to);
    rest = rest.remove(u';').trimmed();
    if (rest.isEmpty() || (text->mid(start, from - start).trimmed().isEmpty() && (rest.startsWith(u'#') || rest.startsWith("//"_L1))))
        text->remove(start, end + 1 - start);
    else
        text->remove(from, to - from);
}

void CompositorFile::sendToasts(const QList<Setting> &known, const Setting &output, const QString &screen)
{
    bool found = false;
    const QList<Rule> all = rules(known);
    for (qsizetype i = all.size() - 1; i >= 0; --i) { // from the end: one can leave
        const Rule &rule = all[i];
        if (rule.titles.isEmpty() || !rule.titles.join(u' ').contains("notificationtoasts"_L1))
            continue;
        found = true;
        if (screen.isEmpty() && rule.hidden == 0 && rule.effects.keys() == QStringList(output.id))
            removeRule(int(i)); // it only had the screen
        else if (!screen.isEmpty() || rule.effects.contains(output.id))
            changeRule(int(i), { { output, screen.isEmpty() ? QVariant() : QVariant(screen) } });
    }
    if (!found && !screen.isEmpty())
        addRule({}, u"^notificationtoasts_.+_desktop"_s, { { output, screen } });
}

QString CompositorFile::chord(const QString &keys)
{
    QStringList parts = keys.toLower().split(u'+');
    const QString key = parts.takeLast().trimmed();
    for (QString &part : parts) {
        part = part.trimmed();
        if (part == "control"_L1)
            part = u"ctrl"_s;
        else if (part == "logo"_L1 || part == "win"_L1)
            part = u"super"_s;
    }
    parts.sort();
    return (parts << key).join(u'+');
}

// ---- Umbriel ---- //

namespace {

class UmbrielFile : public CompositorFile {
public:
    using CompositorFile::CompositorFile;

    QVariant get(const Setting &setting) override
    {
        if (setting.kind == "speed"_L1)
            return pace(setting).time;
        if (setting.kind == "feel"_L1)
            return pace(setting).damping;
        QVariant value;
        for (const QString &file : files())
            for (const Line &line : lines(file))
                if (!line.section && line.path == setting.path)
                    value = read(file, line);
        return value;
    }

    void set(const Setting &setting, const QVariant &value) override
    {
        if (setting.kind == "speed"_L1 || setting.kind == "feel"_L1)
            setPace(setting, value.toDouble());
        else
            assign(setting.path, word(setting, value));
        if (setting.path[0] == "animation"_L1)
            cleanMotion();
    }

    // ---- Rules ---- //

    QList<Rule> rules(const QList<Setting> &known) override
    {
        QList<Rule> list;
        for (const auto &[file, index] : places()) {
            Rule rule;
            QVariantMap values;
            for (const Line &line : lines(file)) {
                if (line.section || line.index != index || line.path.first(2) != ruleList)
                    continue;
                const QString key = line.path.sliced(2).join(u'.');
                const QVariant value = read(file, line);
                if (value.typeId() == QMetaType::QVariantMap && key != "match"_L1)
                    values[key] = value;
                if (value.typeId() == QMetaType::QVariantMap)
                    continue;
                const QStringList several = value.typeId() == QMetaType::QVariantList ? value.toStringList() : QStringList(value.toString());
                if (key == "match.app_id"_L1)
                    rule.apps = several;
                else if (key == "match.title"_L1)
                    rule.titles = several;
                else if (key.startsWith("match."_L1)) {
                    rule.other << key.sliced(6) + u" = "_s + several.join(u", "_s);
                } else
                    values[key] = value;
            }
            for (const Setting &setting : known) {
                const QString key = setting.path.join(u'.');
                QVariant value = values.take(key);
                if (setting.type == "size"_L1) {
                    const QVariant width = values.take(key + u".width"_s);
                    const QVariant height = values.take(key + u".height"_s);
                    value = width.isValid() && height.isValid() ? QVariant(u"%1x%2"_s.arg(width.toInt()).arg(height.toInt())) : QVariant();
                }
                if (value.isValid())
                    rule.effects[setting.id] = value;
            }
            values.removeIf([](const auto &entry) { return entry.value().typeId() == QMetaType::QVariantMap; });
            rule.hidden = int(values.size());
            rule.single = rule.titles.size() <= 1;
            list << rule;
        }
        return list;
    }

    void addRule(const QStringList &apps, const QString &title, const Effects &effects) override
    {
        QString rule = u"[[window_rule]]\n"_s;
        for (const auto &[key, values] : { qMakePair(u"app_id"_s, apps), qMakePair(u"title"_s, title.isEmpty() ? QStringList() : QStringList(title)) })
            if (!values.isEmpty())
                rule += u"match."_s + key + u" = "_s + listed(values) + u'\n';
        rule += u'\n';
        for (const auto &[setting, value] : effects)
            if (value.isValid())
                rule += setting.path.join(u'.') + u" = "_s + word(setting, value) + u'\n';
        append(m_root, rule);
    }

    void changeRule(int index, const Effects &effects) override
    {
        const auto place = places().value(index, { QString(), -1 });
        for (const auto &[setting, value] : effects) {
            const QStringList path = ruleList + setting.path;
            if (setting.type == "size"_L1 || !value.isValid())
                erase(place.first, path, place.second);
            if (value.isValid())
                assignIn(place.first, path, place.second, word(setting, value));
        }
    }

    void matchRule(int index, const QStringList &apps, const QString &title) override
    {
        const auto place = places().value(index, { QString(), -1 });
        for (const auto &[key, values] : { qMakePair(u"app_id"_s, apps), qMakePair(u"title"_s, title.isEmpty() ? QStringList() : QStringList(title)) }) {
            const QStringList path = ruleList + QStringList { u"match"_s, key };
            if (values.isEmpty())
                erase(place.first, path, place.second);
            else
                assignIn(place.first, path, place.second, listed(values));
        }
    }

    void removeRule(int index) override
    {
        const auto place = places().value(index, { QString(), -1 });
        QString content = text(place.first);
        qsizetype from = -1;
        qsizetype to = -1;
        for (const Line &line : lines(place.first))
            if (line.index == place.second && line.path.first(std::min<qsizetype>(2, line.path.size())) == ruleList) {
                from = from < 0 ? line.start : from;
                to = std::max(to, line.end);
            }
        if (from < 0) {
            m_failed = true;
            return;
        }
        to = content.indexOf(u'\n', to);
        to = to < 0 ? content.size() : to + 1;
        while (to < content.size() && content[to] == u'\n')
            ++to;
        put(place.first, content.remove(from, to - from));
    }

    // ---- Session ---- //

    QStringList startup() override { return get(autostart).toStringList(); }

    void addStartup(const QString &command) override
    {
        const auto [file, line] = winner(autostart.path);
        if (file.isEmpty()) {
            assign(autostart.path, u'[' + quoted(command) + u']');
            return;
        }
        QString content = text(file);
        const auto items = Toml::items(content, line.value);
        if (items.isEmpty())
            content.replace(line.value, line.end - line.value, u'[' + quoted(command) + u']');
        else {
            // One on each line, or all on the same one: like the others.
            const qsizetype start = items.last().first;
            const qsizetype before = content.lastIndexOf(u'\n', start) + 1;
            const QString indent = content.mid(before, start - before);
            content.insert(items.last().second, u','+ (before > line.value && indent.trimmed().isEmpty() ? u'\n' + indent : u" "_s) + quoted(command));
        }
        put(file, content);
    }

    void removeStartup(int index) override
    {
        const auto [file, line] = winner(autostart.path);
        const auto items = file.isEmpty() ? QList<QPair<qsizetype, qsizetype>>() : Toml::items(text(file), line.value);
        if (index < 0 || index >= items.size()) {
            m_failed = true;
            return;
        }
        QString content = text(file);
        if (index + 1 < items.size())
            content.remove(items[index].first, items[index + 1].first - items[index].first);
        else if (index > 0)
            content.remove(items[index - 1].second, items[index].second - items[index - 1].second);
        else
            content.replace(line.value, line.end - line.value, u"[]"_s);
        put(file, content);
    }

    QMap<QString, QString> environment() override
    {
        QMap<QString, QString> values;
        for (const QString &file : files())
            for (const Line &line : lines(file))
                if (!line.section && line.path.size() == 2 && line.path[0] == "environment"_L1)
                    values[line.path[1]] = read(file, line).toString();
        return values;
    }

    void setEnvironment(const QString &name, const QString &value) override
    {
        const QStringList path { u"environment"_s, name };
        if (value.isNull())
            eraseAll(path);
        else
            assign(path, quoted(value));
    }

    // ---- Shortcuts ---- //

    QList<Shortcut> shortcuts() override
    {
        QMap<QString, Shortcut> found;
        QStringList order;
        for (const QString &file : files())
            for (const Line &line : lines(file)) {
                if (line.section || line.path.size() != 2 || line.path[0] != "keybinds"_L1)
                    continue;
                const QVariant value = read(file, line);
                const QVariantMap table = value.toMap();
                Shortcut shortcut { line.path[1], table.isEmpty() ? value.toString() : table.value(u"action"_s, table[u"release"_s]).toString() };
                if (shortcut.action.startsWith("spawn "_L1)) {
                    shortcut.command = true;
                    shortcut.action = shortcut.action.sliced(6).trimmed();
                }
                const QString id = chord(shortcut.keys);
                if (!order.contains(id))
                    order << id;
                found[id] = shortcut;
            }
        QList<Shortcut> list;
        for (const QString &id : std::as_const(order))
            if (found[id].action != "unbind"_L1)
                list << found[id];
        return list;
    }

    void setShortcut(const QString &keys, const QString &action, bool command) override
    {
        const QString content = quoted(command ? u"spawn "_s + action : action);
        const QString written = spelled(keys);
        const auto [file, line] = winner({ u"keybinds"_s, written });
        // Its options stay.
        if (!file.isEmpty() && !generated(file))
            if (const QVariantMap table = read(file, line).toMap(); !table.isEmpty()) {
                const QString part = table.contains(u"action"_s) || !table.contains(u"release"_s) ? u"action"_s : u"release"_s;
                assignIn(file, { u"keybinds"_s, written, part }, -1, content);
                // A held key opens an application once. A command that was already there keeps its own way: the volume repeats.
                if (command && part == "action"_L1 && !table.contains(u"repeat"_s) && !table[part].toString().startsWith("spawn "_L1))
                    assignIn(file, { u"keybinds"_s, written, u"repeat"_s }, -1, u"false"_s);
                return;
            }
        // Held keys repeat: an application would open many times.
        assign({ u"keybinds"_s, written }, command ? u"{ action = %1, repeat = false }"_s.arg(content) : content);
    }

    void removeShortcut(const QString &keys) override
    {
        for (QString written = spelled(keys); !winner({ u"keybinds"_s, written }).first.isEmpty(); written = spelled(keys)) {
            eraseAll({ u"keybinds"_s, written });
            if (!winner({ u"keybinds"_s, written }).first.isEmpty()) {
                assign({ u"keybinds"_s, written }, quoted(u"unbind"_s));
                return;
            }
        }
    }

private:
    static inline const QStringList ruleList { u"[]"_s, u"window_rule"_s };
    static inline const Setting autostart { u"autostart"_s, u"list"_s, { u"general"_s, u"autostart"_s }, {}, {}, {}, false };

    QStringList files()
    {
        if (m_files.isEmpty())
            m_files = umbrielFiles(m_root);
        return m_files.isEmpty() ? QStringList(m_root) : m_files;
    }
    QStringList m_files;

    QList<Line> lines(const QString &file)
    {
        // Asked again for each setting: read once for the same text.
        const QString content = text(file);
        auto &[known, list] = m_lines[file];
        if (known.isNull() || known != content) {
            Toml toml(content);
            list = toml.lines();
            m_failed |= toml.failed;
            known = content;
        }
        return list;
    }
    QHash<QString, QPair<QString, QList<Line>>> m_lines;

    QVariant read(const QString &file, const Line &line) { return Toml::read(text(file).mid(line.value, line.end - line.value)); }

    static QString listed(const QStringList &values)
    {
        QString list = u"[\n"_s;
        for (const QString &value : values)
            list += u"  "_s + quoted(value) + u",\n"_s;
        return list + u']';
    }

    // ---- Speed ---- //

    // How an animation moves: a spring, or a number of milliseconds.
    struct Pace {
        bool spring = false;
        double damping = 1; // under 1, it goes too far and comes back
        double time = 250; // until it looks still
    };
    static double settle(double damping) { return damping < 1 ? 4600 / damping : 6600 * damping; }

    Pace pace(const Setting &setting)
    {
        const auto given = [this](const QStringList &path) { return get({ {}, {}, path, {}, {}, {}, false }); };
        const QStringList event = setting.path.first(2);
        QString curve = given(event + QStringList(u"curve"_s)).toString();
        if (curve.isEmpty())
            curve = given({ event[0], u"curve"_s }).toString();
        if (curve.isEmpty())
            curve = setting.fallback.toString();
        Pace pace;
        const QStringList numbers = curve.startsWith("spring:"_L1) ? curve.sliced(7).split(u',') : QStringList();
        double stiffness = numbers.value(1).toDouble();
        pace.damping = numbers.value(0).toDouble();
        if (const QStringList named { event[0], u"springs"_s, curve }; numbers.isEmpty() && given(named + QStringList(u"stiffness"_s)).isValid()) {
            stiffness = given(named + QStringList(u"stiffness"_s)).toDouble();
            pace.damping = given(named + QStringList(u"damping"_s)).toDouble();
        }
        pace.spring = stiffness > 0 && pace.damping > 0;
        if (pace.spring) {
            pace.time = settle(pace.damping) / std::sqrt(stiffness);
            return pace;
        }
        pace.damping = 1;
        for (const QStringList &path : { QStringList { event[0], u"duration_ms"_s }, event + QStringList(u"duration_ms"_s) })
            if (const QVariant time = given(path); time.isValid())
                pace.time = time.toDouble();
        return pace;
    }

    // A spring ignores the milliseconds: its stiffness is its speed. The other curves keep their shape.
    void setPace(const Setting &setting, double value)
    {
        Pace now = pace(setting);
        const QStringList event = setting.path.first(2);
        if (setting.kind == "feel"_L1) {
            now.spring = true;
            now.damping = value;
        } else
            now.time = value;
        if (!now.spring) {
            assign(event + QStringList(u"duration_ms"_s), QString::number(qRound64(now.time)));
            return;
        }
        const double stiffness = std::clamp(std::pow(settle(now.damping) / now.time, 2), 1.0, 10000.0);
        assign(event + QStringList(u"curve"_s), quoted(u"spring:%1,%2"_s.arg(number(now.damping)).arg(qRound64(stiffness))));
    }

    // What Umbriel does not want beside a spring, and for which it calls the files invalid.
    void cleanMotion()
    {
        QSet<QString> events;
        for (const QString &file : files())
            for (const Line &line : lines(file))
                if (!line.section && line.path.size() == 3 && line.path[0] == "animation"_L1 && line.path[2] == "duration_ms"_L1)
                    events << line.path[1];
        const auto springs = [this](const QString &event) { return pace({ {}, {}, { u"animation"_s, event, u"curve"_s }, {}, {}, {}, false }).spring; };
        for (const QString &event : std::as_const(events))
            if (springs(event))
                eraseAll({ u"animation"_s, event, u"duration_ms"_s });
        // It needs a shader.
        const QStringList style { u"animation"_s, u"workspaces"_s, u"style"_s };
        if (get({ {}, {}, style, {}, {}, {}, false }).toString() == "reveal"_L1 && springs(style[1]))
            eraseAll(style);
    }

    static QString word(const Setting &setting, const QVariant &value)
    {
        if (setting.type == "bool"_L1)
            return value.toBool() ? u"true"_s : u"false"_s;
        if (setting.type == "int"_L1)
            return QString::number(qRound64(value.toDouble()));
        if (setting.type == "float"_L1)
            return number(value.toDouble());
        if (setting.type == "size"_L1)
            return u"{ width = %1, height = %2 }"_s.arg(value.toString().section(u'x', 0, 0).toInt()).arg(value.toString().section(u'x', 1, 1).toInt());
        // The number of a workspace, or its name.
        if (setting.type == "place"_L1 && value.toInt() > 0)
            return QString::number(value.toInt());
        return quoted(value.toString());
    }

    static QString dotted(const QStringList &path)
    {
        QStringList parts;
        for (const QString &part : path)
            parts << umbrielKey(part);
        return parts.join(u'.');
    }

    void append(const QString &file, const QString &section)
    {
        QString content = text(file);
        if (!content.isEmpty() && !content.endsWith(u'\n'))
            content += u'\n';
        put(file, content + (content.isEmpty() ? u""_s : u"\n"_s) + section);
    }

    // The last file that gives a setting is the one that counts.
    QPair<QString, Line> winner(const QStringList &path)
    {
        QPair<QString, Line> found;
        for (const QString &file : files())
            for (const Line &line : lines(file))
                if (!line.section && line.path == path)
                    found = { file, line };
        return found;
    }

    void assign(const QStringList &path, const QString &value)
    {
        const QString file = winner(path).first;
        if (!file.isEmpty()) {
            // The main file is read after the ones it includes.
            assignIn(generated(file) ? m_root : file, path, -1, value);
            return;
        }
        // New: beside the settings of the same kind.
        QString best = m_root;
        for (qsizetype size = path.size() - 1; size > 0; --size) {
            const auto near = [&](const QString &file) {
                const QList<Line> list = lines(file);
                return std::any_of(list.begin(), list.end(), [&](const Line &line) { return line.index < 0 && line.path.size() >= size && line.path.first(size) == path.first(size); });
            };
            QStringList choices = files();
            choices.removeAll(m_root);
            choices.prepend(m_root);
            const auto it = std::find_if(choices.begin(), choices.end(), [&](const QString &file) { return !generated(file) && near(file); });
            if (it != choices.end()) {
                best = *it;
                break;
            }
        }
        assignIn(best, path, -1, value);
    }

    void assignIn(const QString &file, const QStringList &path, int index, const QString &value)
    {
        QString content = text(file);
        const QList<Line> list = lines(file);
        if (m_failed || file.isEmpty()) {
            m_failed = true;
            return;
        }
        const Line *old = nullptr;
        const Line *parent = nullptr; // a table between braces
        const Line *beside = nullptr; // the last setting of the same section
        const Line *header = nullptr;
        for (const Line &line : list) {
            if (line.index != index)
                continue;
            const QStringList section = path.first(path.size() - 1);
            if (line.section)
                header = line.path == section || (index >= 0 && line.path == path.first(2)) ? &line : header;
            else if (line.path == path)
                old = &line;
            else if (line.path == section && content[line.value] == u'{')
                parent = &line;
            else if (!line.inside && line.path.size() == path.size() && line.path.first(section.size()) == section)
                beside = &line;
        }
        if (old)
            content.replace(old->value, old->end - old->value, value);
        else if (parent) {
            const qsizetype brace = parent->end - 1;
            const QString before = content.mid(parent->value + 1, brace - parent->value - 1);
            qsizetype at = brace;
            while (at > parent->value + 1 && content[at - 1].isSpace())
                --at;
            content.insert(at, (before.trimmed().isEmpty() ? u" "_s : before.trimmed().endsWith(u',') ? u" "_s : u", "_s) + umbrielKey(path.last()) + u" = "_s + value + (at == brace ? u" "_s : u""_s));
        } else if (beside || header) {
            const Line &near = beside ? *beside : *header;
            const QString indent = beside ? content.mid(content.lastIndexOf(u'\n', near.start) + 1, near.start - content.lastIndexOf(u'\n', near.start) - 1) : QString();
            // After the comment that ends the line.
            qsizetype end = content.indexOf(u'\n', near.end);
            end = end < 0 ? content.size() : end;
            content.insert(end, u'\n' + (indent.trimmed().isEmpty() ? indent : QString()) + dotted(path.sliced(near.header)) + u" = "_s + value);
        } else {
            append(file, u'[' + dotted(path.first(path.size() - 1)) + u"]\n"_s + dotted(path.sliced(path.size() - 1)) + u" = "_s + value + u'\n');
            return;
        }
        put(file, content);
    }

    // With what is under it.
    void erase(const QString &file, const QStringList &path, int index)
    {
        for (bool again = true; again;) {
            again = false;
            for (const Line &line : lines(file))
                if (!line.section && line.index == index && line.path.size() >= path.size() && line.path.first(path.size()) == path) {
                    QString content = text(file);
                    qsizetype from = line.start;
                    qsizetype to = line.end;
                    if (line.inside) {
                        // With one of the commas around it.
                        qsizetype next = to;
                        while (next < content.size() && content[next].isSpace())
                            ++next;
                        if (next < content.size() && content[next] == u',')
                            to = next + 1;
                        else {
                            while (from > 0 && content[from - 1].isSpace())
                                --from;
                            from -= from > 0 && content[from - 1] == u',' ? 1 : 0;
                        }
                        content.remove(from, to - from);
                    } else
                        cut(&content, from, to);
                    put(file, content);
                    again = true;
                    break;
                }
        }
    }

    void eraseAll(const QStringList &path)
    {
        for (const QString &file : files())
            if (!generated(file))
                erase(file, path, -1);
    }

    // The file and the place in this file of each rule, in their order.
    QList<QPair<QString, int>> places()
    {
        QList<QPair<QString, int>> list;
        for (const QString &file : files())
            for (const Line &line : lines(file))
                if (line.section && line.path == ruleList)
                    list << qMakePair(file, line.index);
        return list;
    }

    // The keys as the person wrote them.
    QString spelled(const QString &keys)
    {
        for (const QString &file : files())
            for (const Line &line : lines(file))
                if (line.path.size() == 2 && !line.section && line.path[0] == "keybinds"_L1 && chord(line.path[1]) == chord(keys))
                    return line.path[1];
        return keys;
    }
};

// ---- Niri ---- //

class NiriFile : public CompositorFile {
public:
    using CompositorFile::CompositorFile;

    struct Place {
        QString file;
        Node node;
    };

    QVariant get(const Setting &setting) override
    {
        if (setting.kind == "corner"_L1) {
            const QList<Place> all = find(QStringList { u"window-rule"_s } + setting.path);
            return all.isEmpty() ? QVariant() : convert(setting, all.last().node.arguments.value(0));
        }
        return value(find(setting.path), setting);
    }

    void set(const Setting &setting, const QVariant &wanted) override
    {
        const QStringList path = setting.kind == "corner"_L1 ? QStringList { u"window-rule"_s } + setting.path : setting.path;
        if (setting.kind == "corner"_L1 && find(path).isEmpty() && find({ u"window-rule"_s }).isEmpty()) {
            // Before the other rules: they decide for their windows.
            qsizetype at = -1;
            for (const Node &node : top(m_root))
                if (at < 0 && !node.ignored && node.name == "window-rule"_L1)
                    at = text(m_root).lastIndexOf(u'\n', node.start) + 1;
            QString content = text(m_root);
            const QString rule = u"window-rule {\n    %1 %2\n    clip-to-geometry true\n}\n\n"_s.arg(setting.path.last(), word(setting, wanted));
            if (at < 0)
                append(rule.trimmed() + u'\n');
            else
                put(m_root, content.insert(at, rule));
            return;
        }
        if (setting.kind == "state"_L1) {
            const QList<Place> sections = find(path);
            const QString yes = wanted.toBool() ? u"on"_s : u"off"_s;
            const QString no = wanted.toBool() ? u"off"_s : u"on"_s;
            QString file;
            for (const Place &place : sections)
                if (!generated(place.file))
                    file = place.file;
            if (!file.isEmpty())
                for (const QString &name : { no, yes })
                    remove(path + QStringList(name), file);
            if (value(find(path), setting).toBool() != wanted.toBool())
                add(path + QStringList(yes), yes);
            return;
        }
        if (setting.kind == "flag"_L1 || setting.kind == "presence"_L1) {
            if (value(find(path), setting).toBool() == wanted.toBool())
                return;
            for (const Place &place : find(path))
                if (!generated(place.file))
                    remove(path, place.file);
            if (value(find(path), setting).toBool() != wanted.toBool())
                add(path, wanted.toBool() ? path.last() : path.last() + u" false"_s);
            return;
        }
        if (setting.kind == "only"_L1) {
            // The one beside it goes away.
            const QStringList section = path.first(path.size() - 1);
            for (const Place &place : find(section))
                if (!generated(place.file))
                    remove(section, place.file);
            add(section, u"%1 { %2 %3; }"_s.arg(section.last(), path.last(), word(setting, wanted)));
            return;
        }
        const QList<Place> all = find(path);
        if (all.isEmpty() || generated(all.last().file)) {
            add(path, path.last() + u' ' + word(setting, wanted));
            return;
        }
        QString content = text(all.last().file);
        writeValue(&content, all.last().node, word(setting, wanted));
        put(all.last().file, content);
    }

    // ---- Rules ---- //

    QList<Rule> rules(const QList<Setting> &known) override
    {
        QList<Rule> list;
        for (const Place &place : ruleNodes()) {
            Rule rule;
            Kdl kdl(text(place.file));
            int matches = 0;
            bool plain = true;
            QStringList names;
            for (const Node &child : kdl.children(place.node)) {
                if (child.ignored)
                    continue;
                if (child.name != "match"_L1 && child.name != "exclude"_L1) {
                    names << child.name;
                    continue;
                }
                QMap<QString, QString> rest = child.properties;
                if (child.name == "match"_L1) {
                    ++matches;
                    if (rest.contains(u"app-id"_s))
                        rule.apps << rest.take(u"app-id"_s);
                    if (rest.contains(u"title"_s))
                        rule.titles << rest.take(u"title"_s);
                } else
                    plain = false;
                plain &= rest.isEmpty();
                for (auto it = rest.cbegin(); it != rest.cend(); ++it)
                    rule.other << (child.name == "match"_L1 ? u""_s : u"exclude "_s) + it.key() + u" = "_s + it.value();
            }
            for (const Setting &setting : known) {
                const QVariant found = ruleValue(place, setting);
                if (!found.isValid())
                    continue;
                rule.effects[setting.id] = found;
                for (const QString &name : ruleNames(setting))
                    names.removeAll(name);
            }
            rule.hidden = int(names.size());
            // Several "match": one is enough. With the same title everywhere, it is a list of applications.
            const bool same = rule.titles.isEmpty() || (rule.titles.size() == matches && rule.titles.count(rule.titles.first()) == matches);
            rule.titles.removeDuplicates();
            rule.single = plain && same && (matches <= 1 || rule.apps.size() == matches);
            list << rule;
        }
        return list;
    }

    void addRule(const QStringList &apps, const QString &title, const Effects &effects) override
    {
        QString rule = u"window-rule {\n"_s;
        for (const QString &match : matchers(apps, title))
            rule += u"    "_s + match + u'\n';
        for (const auto &[setting, value] : effects)
            if (value.isValid())
                for (const QString &line : ruleLines(setting, value))
                    rule += u"    "_s + line + u'\n';
        append(rule + u"}\n"_s);
    }

    void changeRule(int index, const Effects &effects) override
    {
        for (const auto &[setting, value] : effects) {
            for (const QString &name : ruleNames(setting))
                for (bool again = true; again;) {
                    again = false;
                    const Place place = ruleNodes().value(index);
                    if (place.file.isEmpty()) {
                        m_failed = true;
                        return;
                    }
                    Kdl kdl(text(place.file));
                    for (const Node &child : kdl.children(place.node)) {
                        if (child.ignored || child.name != name)
                            continue;
                        const Node *old = &child;
                        const QList<Node> deeper = setting.path.size() > 1 ? kdl.children(child) : QList<Node>();
                        if (setting.path.size() > 1) {
                            old = nullptr;
                            for (const Node &node : deeper)
                                if (!node.ignored && node.name == setting.path[1])
                                    old = &node;
                            if (!old)
                                continue;
                            // An empty section would stay behind.
                            if (deeper.size() == 1)
                                old = &child;
                        }
                        QString content = text(place.file);
                        cut(&content, old->start, old->end);
                        put(place.file, content);
                        again = true;
                        break;
                    }
                }
            if (!value.isValid())
                continue;
            for (const QString &line : ruleLines(setting, value)) {
                const Place place = ruleNodes().value(index);
                QString content = text(place.file);
                // Other settings of the same section stay with it.
                if (setting.path.size() > 1) {
                    const Node *section = nullptr;
                    const QList<Node> list = Kdl(content).children(place.node);
                    for (const Node &node : list)
                        if (!node.ignored && node.name == setting.path[0])
                            section = &node;
                    if (section) {
                        insertChild(&content, *section, setting.path[1] + u' ' + word(setting, value));
                        put(place.file, content);
                        continue;
                    }
                }
                insertChild(&content, place.node, line);
                put(place.file, content);
            }
        }
    }

    void matchRule(int index, const QStringList &apps, const QString &title) override
    {
        const Place place = ruleNodes().value(index);
        if (place.file.isEmpty()) {
            m_failed = true;
            return;
        }
        QString content = text(place.file);
        // The new ones take the place of the first one.
        const QStringList matches = matchers(apps, title);
        QList<Node> old = Kdl(content).children(place.node);
        old.removeIf([](const Node &node) { return node.ignored || node.name != "match"_L1; });
        for (qsizetype i = old.size() - 1; i >= 0; --i) {
            if (i > 0 || matches.isEmpty()) {
                cut(&content, old[i].start, old[i].end);
                continue;
            }
            const QString before = content.mid(content.lastIndexOf(u'\n', old[i].start) + 1, old[i].start - content.lastIndexOf(u'\n', old[i].start) - 1);
            content.replace(old[i].start, old[i].end - old[i].start, matches.join(u'\n' + (before.trimmed().isEmpty() ? before : QString())));
        }
        if (old.isEmpty() && !matches.isEmpty())
            insertChild(&content, place.node, matches.join(u'\n'));
        put(place.file, content);
    }

    void removeRule(int index) override { removeNode(ruleNodes().value(index)); }

    // ---- Session ---- //

    QStringList startup() override
    {
        QStringList list;
        for (const Place &place : startupNodes())
            list << command(place.node);
        return list;
    }
    void addStartup(const QString &command) override
    {
        const QString line = u"spawn-sh-at-startup "_s + quoted(command);
        for (qsizetype i = startupNodes().size() - 1; i >= 0; --i)
            if (const Place place = startupNodes()[i]; !generated(place.file)) {
                QString content = text(place.file);
                qsizetype end = content.indexOf(u'\n', place.node.end);
                put(place.file, content.insert(end < 0 ? content.size() : end, u'\n' + line));
                return;
            }
        append(line + u'\n');
    }
    void removeStartup(int index) override { removeNode(startupNodes().value(index)); }

    QMap<QString, QString> environment() override
    {
        QMap<QString, QString> values;
        for (const Place &place : find({ u"environment"_s }))
            for (const Node &node : Kdl(text(place.file)).children(place.node))
                if (!node.ignored) {
                    if (node.arguments.value(0) == "null"_L1 && !text(place.file).mid(node.start, node.end - node.start).contains(u'"'))
                        values.remove(node.name);
                    else
                        values[node.name] = node.arguments.value(0);
                }
        return values;
    }
    void setEnvironment(const QString &name, const QString &value) override
    {
        const QStringList path { u"environment"_s, name };
        const QList<Place> all = find(path);
        if (value.isNull()) {
            for (const Place &place : all)
                remove(path, place.file);
        } else if (all.isEmpty())
            add(path, nodeName(name) + u' ' + quoted(value));
        else {
            QString content = text(all.last().file);
            writeValue(&content, all.last().node, quoted(value));
            put(all.last().file, content);
        }
    }

    // ---- Shortcuts ---- //

    QList<Shortcut> shortcuts() override
    {
        QMap<QString, Shortcut> found;
        QStringList order;
        for (const Place &place : bindNodes()) {
            Kdl kdl(text(place.file));
            Shortcut shortcut { place.node.name, {} };
            for (Node action : kdl.children(place.node)) {
                if (action.ignored)
                    continue;
                // { press { … } release { … } }: what it does is one step deeper.
                if ((action.name == "press"_L1 || action.name == "release"_L1) && action.open >= 0) {
                    const QList<Node> inside = kdl.children(action);
                    const auto first = std::ranges::find(inside, false, &Node::ignored);
                    if (first == inside.end())
                        continue;
                    action = *first;
                }
                shortcut.command = action.name == "spawn"_L1 || action.name == "spawn-sh"_L1;
                shortcut.action = shortcut.command ? command(action) : text(place.file).mid(action.start, action.end - action.start).trimmed();
                break;
            }
            const QString id = chord(shortcut.keys);
            if (!order.contains(id))
                order << id;
            found[id] = shortcut;
        }
        QList<Shortcut> list;
        for (const QString &id : std::as_const(order))
            list << found[id];
        return list;
    }

    void setShortcut(const QString &keys, const QString &action, bool command) override
    {
        const QString content = command ? u"spawn-sh "_s + quoted(action) : action;
        Place old;
        for (const Place &place : bindNodes())
            if (chord(place.node.name) == chord(keys))
                old = place;
        if (old.file.isEmpty() || generated(old.file)) {
            add({ u"binds"_s, keys }, u"%1%2 { %3; }"_s.arg(nodeName(keys), command ? u" repeat=false"_s : u""_s, content));
            return;
        }
        QString text = this->text(old.file);
        if (old.node.open < 0)
            text.insert(old.node.end, u" { %1; }"_s.arg(content));
        else {
            // Done when the key goes up: it stays so.
            const QList<Node> parts = Kdl(text).children(old.node);
            const auto real = [](const Node &part) { return !part.ignored; };
            const bool release = std::ranges::count_if(parts, real) == 1 && std::ranges::find_if(parts, real)->name == "release"_L1;
            // The title of the old action would lie in the help of Niri.
            static const QRegularExpression title(u"hotkey-overlay-title=\"(?:\\\\.|[^\"\\\\])*\"\\s*"_s);
            QString head = text.mid(old.node.start, old.node.open - old.node.start).remove(title);
            // A held key opens an application once. A command that was already there keeps its own way: the volume repeats.
            if (command && !release && !head.contains("repeat="_L1) && !QStringView(text).mid(old.node.open, old.node.close - old.node.open).contains("spawn"_L1))
                head += u"repeat=false "_s;
            text.replace(old.node.start, old.node.close + 1 - old.node.start, (release ? u"%1{ release { %2; }; }"_s : u"%1{ %2; }"_s).arg(head, content));
        }
        put(old.file, text);
    }

    void removeShortcut(const QString &keys) override
    {
        for (bool again = true; again;) {
            again = false;
            for (const Place &place : bindNodes())
                if (chord(place.node.name) == chord(keys)) {
                    removeNode(place);
                    again = !m_failed;
                    break;
                }
        }
    }

private:
    QList<Node> top(const QString &file)
    {
        // Asked again for each setting: read once for the same text.
        const QString content = text(file);
        auto &[known, list] = m_tops[file];
        if (known.isNull() || known != content) {
            Kdl kdl(content);
            list = kdl.nodes(0);
            m_failed |= kdl.failed;
            known = content;
        }
        return list;
    }
    QHash<QString, QPair<QString, QList<Node>>> m_tops;

    // All the pieces of the files, in the order Niri reads them.
    QList<Place> pieces()
    {
        QList<Place> list;
        QStringList open;
        collect(m_root, &open, &list);
        return list;
    }
    void collect(const QString &file, QStringList *open, QList<Place> *list)
    {
        const QString real = QFileInfo(file).canonicalFilePath();
        if (open->contains(real) || open->size() > 20 || (file != m_root && real.isEmpty()))
            return;
        open->append(real);
        for (const Node &node : top(file)) {
            if (node.ignored)
                continue;
            if (node.name == "include"_L1 && !node.arguments.isEmpty())
                collect(included(node.arguments.first(), file), open, list);
            else
                list->append({ file, node });
        }
        open->removeLast();
    }

    // The last one wins. Some sections are taken whole: the last one hides the others.
    QList<Place> find(const QStringList &path)
    {
        static const QSet<QString> whole { u"xkb"_s, u"touchpad"_s, u"mouse"_s, u"trackpoint"_s, u"trackball"_s, u"tablet"_s, u"touch"_s, u"struts"_s, u"default-column-width"_s,
            u"workspace-switch"_s, u"window-open"_s, u"window-close"_s };
        QList<Place> found;
        for (const Place &place : pieces())
            if (place.node.name == path.first() && (path.first() != "window-rule"_L1 || everywhere(place)))
                found << place;
        for (qsizetype i = 1; i < path.size(); ++i) {
            if (whole.contains(path[i - 1]) && found.size() > 1)
                found = { found.last() };
            QList<Place> next;
            for (const Place &place : std::as_const(found))
                for (const Node &child : Kdl(text(place.file)).children(place.node))
                    if (!child.ignored && child.name == path[i])
                        next << Place { place.file, child };
            found = next;
        }
        return found;
    }

    // A rule without conditions.
    bool everywhere(const Place &place)
    {
        const QList<Node> children = Kdl(text(place.file)).children(place.node);
        return std::none_of(children.begin(), children.end(), [](const Node &node) { return !node.ignored && (node.name == "match"_L1 || node.name == "exclude"_L1); });
    }

    static QVariant convert(const Setting &setting, const QString &word)
    {
        if (setting.type == "bool"_L1)
            return word != "false"_L1;
        if (setting.type == "int"_L1 || setting.type == "float"_L1) {
            bool right = false;
            const double number = word.toDouble(&right);
            return right ? QVariant(number) : QVariant();
        }
        return word;
    }

    QVariant value(const QList<Place> &found, const Setting &setting)
    {
        if (setting.kind == "state"_L1) {
            bool on = setting.fallback.toBool();
            for (const Place &place : found) {
                QStringList names;
                for (const Node &child : Kdl(text(place.file)).children(place.node))
                    if (!child.ignored)
                        names << child.name;
                on = names.contains(u"on"_s) || (on && !names.contains(u"off"_s));
                // The section alone turns the border on in the main file.
                on |= setting.path.last() == "border"_L1 && place.file == m_root && !names.contains(u"off"_s);
            }
            return on;
        }
        if (setting.kind == "flag"_L1 || setting.kind == "presence"_L1)
            return !found.isEmpty() && found.last().node.arguments.value(0) != "false"_L1;
        if (found.isEmpty() || found.last().node.arguments.isEmpty())
            return {};
        return convert(setting, found.last().node.arguments.first());
    }

    static QString word(const Setting &setting, const QVariant &value)
    {
        if (setting.type == "bool"_L1)
            return setting.word.isEmpty() ? (value.toBool() ? u"true"_s : u"false"_s) : quoted(setting.word);
        if (setting.type == "int"_L1)
            return QString::number(qRound64(value.toDouble()));
        if (setting.type == "float"_L1)
            return number(value.toDouble());
        return quoted(value.toString());
    }

    static QString nodeName(const QString &name)
    {
        static const QRegularExpression plain(u"^[A-Za-z_][A-Za-z0-9_+-]*$"_s);
        return plain.match(name).hasMatch() ? name : quoted(name);
    }

    void append(const QString &section)
    {
        QString content = text(m_root);
        if (!content.isEmpty() && !content.endsWith(u'\n'))
            content += u'\n';
        put(m_root, content + (content.isEmpty() ? u""_s : u"\n"_s) + section);
    }

    static void writeValue(QString *text, const Node &node, const QString &word)
    {
        if (node.places.isEmpty())
            text->insert(node.start + (text->at(node.start) == u'"' ? text->indexOf(u'"', node.start + 1) + 1 - node.start : node.name.size()), u' ' + word);
        else
            text->replace(node.places.first().first, node.places.first().second - node.places.first().first, word);
    }

    static void insertChild(QString *text, const Node &node, const QString &line)
    {
        const qsizetype begin = text->lastIndexOf(u'\n', node.start) + 1;
        QString outer = text->mid(begin, node.start - begin);
        if (!outer.trimmed().isEmpty())
            outer.clear();
        QString indent = outer + u"    "_s;
        if (node.open < 0) {
            text->insert(node.end, u" {\n"_s + indent + QString(line).replace(u'\n', u'\n' + indent) + u'\n' + outer + u'}');
            return;
        }
        const QList<Node> children = Kdl(*text).children(node);
        if (!children.isEmpty()) {
            const qsizetype from = text->lastIndexOf(u'\n', children.first().start) + 1;
            const QString before = text->mid(from, children.first().start - from);
            if (from > node.open && before.trimmed().isEmpty())
                indent = before;
        }
        const QString full = indent + QString(line).replace(u'\n', u'\n' + indent) + u'\n';
        const qsizetype start = text->lastIndexOf(u'\n', node.close) + 1;
        if (start > node.open && text->mid(start, node.close - start).trimmed().isEmpty())
            text->insert(start, full);
        else
            text->insert(node.close, (text->mid(node.open + 1, node.close - node.open - 1).trimmed().isEmpty() ? u"\n"_s : u";\n"_s) + full + outer);
    }

    // A new setting: in the last section that can hold it, or in a new one.
    void add(const QStringList &path, const QString &line)
    {
        for (qsizetype size = path.size() - 1; size > 0; --size) {
            QList<Place> sections = find(path.first(size));
            sections.removeIf([this](const Place &place) { return generated(place.file); });
            // Beside the ones of the person, not in a file that a shell shares.
            if (sections.isEmpty())
                continue;
            QString content = text(sections.last().file);
            insertChild(&content, sections.last().node, nested(path, size, line));
            put(sections.last().file, content);
            return;
        }
        append(nested(path, 0, line) + u'\n');
    }
    QString nested(const QStringList &path, qsizetype from, QString line)
    {
        for (qsizetype i = path.size() - 2; i >= from; --i) {
            QString before;
            // Without this word, a border section would turn the borders on.
            if (path[i] == "border"_L1 && line != "on"_L1 && line != "off"_L1)
                before = u"    off\n"_s;
            line = nodeName(path[i]) + u" {\n"_s + before + u"    "_s + line.replace(u'\n', u"\n    "_s) + u"\n}"_s;
        }
        return line;
    }

    void remove(const QStringList &path, const QString &file)
    {
        for (bool again = true; again;) {
            again = false;
            for (const Place &place : find(path))
                if (place.file == file) {
                    removeNode(place);
                    again = !m_failed;
                    break;
                }
        }
    }
    void removeNode(const Place &place)
    {
        if (place.file.isEmpty() || generated(place.file)) {
            m_failed = true;
            return;
        }
        QString content = text(place.file);
        cut(&content, place.node.start, place.node.end);
        put(place.file, content);
    }

    QList<Place> named(const QStringList &names)
    {
        QList<Place> list = pieces();
        list.removeIf([&](const Place &place) { return !names.contains(place.node.name); });
        return list;
    }
    QList<Place> ruleNodes() { return named({ u"window-rule"_s }); }
    QList<Place> startupNodes() { return named({ u"spawn-at-startup"_s, u"spawn-sh-at-startup"_s }); }
    QList<Place> bindNodes()
    {
        QList<Place> list;
        for (const Place &place : named({ u"binds"_s }))
            for (const Node &node : Kdl(text(place.file)).children(place.node))
                if (!node.ignored)
                    list << Place { place.file, node };
        return list;
    }

    // As it would be typed in a terminal.
    static QString command(const Node &node)
    {
        if (node.arguments.size() == 1)
            return node.arguments.first();
        QStringList words;
        for (const QString &word : node.arguments) {
            static const QRegularExpression plain(u"^[A-Za-z0-9_@%+=:,./-]+$"_s);
            words << (plain.match(word).hasMatch() ? word : u'\'' + QString(word).replace(u'\'', u"'\\''"_s) + u'\'');
        }
        return words.join(u' ');
    }

    static QStringList matchers(const QStringList &apps, const QString &title)
    {
        const QString more = title.isEmpty() ? QString() : u" title="_s + quoted(title);
        QStringList list;
        for (const QString &app : apps)
            list << u"match app-id="_s + quoted(app) + more;
        if (list.isEmpty() && !more.isEmpty())
            list << u"match"_s + more;
        return list;
    }

    // The names that a setting uses in a rule.
    static QStringList ruleNames(const Setting &setting)
    {
        if (setting.type == "size"_L1)
            return { u"default-column-width"_s, u"default-window-height"_s };
        if (setting.kind == "corner"_L1)
            return { setting.path.first(), u"clip-to-geometry"_s };
        return { setting.path.first() };
    }

    QVariant ruleValue(const Place &place, const Setting &setting)
    {
        Kdl kdl(text(place.file));
        const auto child = [&](const Node &node, const QString &name) {
            Node found;
            for (const Node &one : kdl.children(node))
                if (!one.ignored && one.name == name)
                    found = one;
            return found;
        };
        if (setting.type == "size"_L1) {
            const QString width = child(child(place.node, u"default-column-width"_s), u"fixed"_s).arguments.value(0);
            const QString height = child(child(place.node, u"default-window-height"_s), u"fixed"_s).arguments.value(0);
            return width.isEmpty() || height.isEmpty() ? QVariant() : QVariant(width + u'x' + height);
        }
        Node node = place.node;
        for (const QString &name : setting.path)
            node = child(node, name);
        if (node.name.isEmpty())
            return {};
        if (!setting.word.isEmpty())
            return node.arguments.value(0) == setting.word ? QVariant(true) : QVariant();
        return node.arguments.isEmpty() ? QVariant() : convert(setting, node.arguments.first());
    }

    static QStringList ruleLines(const Setting &setting, const QVariant &value)
    {
        if (setting.type == "size"_L1)
            return { u"default-column-width { fixed %1; }"_s.arg(value.toString().section(u'x', 0, 0).toInt()),
                u"default-window-height { fixed %1; }"_s.arg(value.toString().section(u'x', 1, 1).toInt()) };
        if (!setting.word.isEmpty() && !value.toBool())
            return {};
        const QString line = setting.path.last() + u' ' + word(setting, value);
        if (setting.kind == "corner"_L1)
            return { line, u"clip-to-geometry true"_s };
        return { setting.path.size() > 1 ? u"%1 { %2; }"_s.arg(setting.path.first(), line) : line };
    }
};

} // namespace

std::unique_ptr<CompositorFile> CompositorFile::open(bool niri, const QString &root)
{
    if (niri)
        return std::make_unique<NiriFile>(root);
    return std::make_unique<UmbrielFile>(root);
}
