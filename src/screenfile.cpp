#include "screenfile.h"

#include "configtext.h"

#include <QFileInfo>
#include <QPoint>
#include <QRegularExpression>
#include <QSet>

using namespace Qt::StringLiterals;
using namespace ConfigText;

namespace {

bool same(const QString &one, const QString &other)
{
    return one.compare(other, Qt::CaseInsensitive) == 0;
}

bool isScreen(const Node &node, const QStringList &names)
{
    return !node.ignored && node.name == "output"_L1 && !node.arguments.isEmpty()
        && std::any_of(names.begin(), names.end(), [&](const QString &name) { return same(name, node.arguments.first()); });
}

// The first section wins for Niri, wherever it is.
bool searchNiri(const QString &path, const QStringList &names, QSet<QString> *seen, ScreenFile::Place *place)
{
    const QString real = QFileInfo(path).canonicalFilePath();
    if (real.isEmpty() || seen->contains(real) || seen->size() > 100)
        return false;
    seen->insert(real);
    const QString text = readText(path);
    Kdl kdl(text);
    for (const Node &node : kdl.nodes(0)) {
        if (isScreen(node, names)) {
            *place = { path, node.arguments.first() };
            return true;
        }
        if (!node.ignored && node.name == "include"_L1 && !node.arguments.isEmpty() && searchNiri(included(node.arguments.first(), path), names, seen, place))
            return true;
    }
    return false;
}

} // namespace

namespace ScreenFile {

Place findNiri(const QString &root, const QStringList &names)
{
    Place place { root, {} };
    QSet<QString> seen;
    searchNiri(root, names, &seen, &place);
    return place;
}

Place findUmbriel(const QString &root, const QStringList &names)
{
    const QStringList files = umbrielFiles(root);

    QMap<QString, QPair<QString, QString>> found; // name: file, section
    for (const QString &file : files) {
        const QString text = readText(file);
        Toml toml(text);
        for (const Line &line : toml.lines())
            if (line.path.size() >= 2 && line.path[0] == "output"_L1)
                for (const QString &name : names)
                    if (same(name, line.path[1]))
                        found[name] = { file, line.path[1] };
    }
    // The section of the monitor wins over the one of the port.
    for (qsizetype i = names.size() - 1; i >= 0; --i)
        if (found.contains(names[i]))
            return { found[names[i]].first, found[names[i]].second };

    // A file made for the screens is a better place than the main one.
    static const QRegularExpression made(u"output|screen|monitor|display"_s, QRegularExpression::CaseInsensitiveOption);
    for (const QString &file : files)
        if (made.match(QFileInfo(file).fileName()).hasMatch())
            return { file, {} };
    return { root, {} };
}

QString editNiri(const QString &source, const QString &section, const QString &name, const QVariantMap &values)
{
    QString text = source;
    if (section.isEmpty()) {
        if (!text.isEmpty() && !text.endsWith(u'\n'))
            text += u'\n';
        text += (text.isEmpty() ? u""_s : u"\n"_s) + u"output "_s + quoted(name) + u" {\n}\n"_s;
    }
    const QString wanted = section.isEmpty() ? name : section;

    // A null line removes the setting.
    QList<QPair<QString, QString>> settings;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (it.key() == "enabled"_L1)
            settings << qMakePair(u"off"_s, it->toBool() ? QString() : u"off"_s);
        else if (it.key() == "mode"_L1)
            settings << qMakePair(u"modeline"_s, QString()) << qMakePair(u"mode"_s, u"mode "_s + quoted(it->toString()));
        else if (it.key() == "scale"_L1)
            settings << qMakePair(u"scale"_s, u"scale "_s + number(it->toDouble()));
        else if (it.key() == "transform"_L1)
            settings << qMakePair(u"transform"_s, u"transform "_s + quoted(it->toString()));
        else if (it.key() == "position"_L1)
            settings << qMakePair(u"position"_s, u"position x=%1 y=%2"_s.arg(it->toPoint().x()).arg(it->toPoint().y()));
        else if (it.key() == "vrr"_L1)
            settings << qMakePair(u"variable-refresh-rate"_s,
                it->toString() == "off"_L1 ? QString() : it->toString() == "demand"_L1 ? u"variable-refresh-rate on-demand=true"_s : u"variable-refresh-rate"_s);
    }

    for (const auto &[key, line] : std::as_const(settings)) {
        Kdl kdl(text);
        const QList<Node> nodes = kdl.nodes(0, nullptr);
        const auto screen = std::find_if(nodes.begin(), nodes.end(), [&](const Node &node) { return isScreen(node, { wanted }); });
        if (kdl.failed || screen == nodes.end())
            return {};
        if (screen->open < 0) {
            if (!line.isNull())
                text.insert(screen->end, u" {\n    "_s + line + u"\n}"_s);
            continue;
        }
        const QList<Node> children = kdl.nodes(screen->open + 1);
        const auto old = std::find_if(children.begin(), children.end(), [&](const Node &node) { return !node.ignored && node.name == key; });
        if (old != children.end()) {
            if (!line.isNull()) {
                text.replace(old->start, old->end - old->start, line);
                continue;
            }
            // The whole line goes when nothing else is on it.
            const qsizetype from = text.lastIndexOf(u'\n', old->start - 1) + 1;
            qsizetype to = text.indexOf(u'\n', old->end);
            to = to < 0 ? text.size() : to;
            const QString rest = text.mid(from, old->start - from) + text.mid(old->end, to - old->end);
            if (QString(rest).remove(u';').trimmed().isEmpty())
                text.remove(from, to + 1 - from);
            else
                text.remove(old->start, old->end - old->start);
        } else if (!line.isNull()) {
            QString indent = u"    "_s;
            if (!children.isEmpty()) {
                const qsizetype from = text.lastIndexOf(u'\n', children.first().start - 1) + 1;
                const QString before = text.mid(from, children.first().start - from);
                if (from > screen->open && before.trimmed().isEmpty())
                    indent = before;
            }
            const qsizetype start = text.lastIndexOf(u'\n', screen->close) + 1;
            if (start > screen->open && text.mid(start, screen->close - start).trimmed().isEmpty())
                text.insert(start, indent + line + u'\n');
            else
                text.insert(screen->close, u'\n' + indent + line + u'\n');
        }
    }
    return text;
}

QMap<QString, QString> umbrielWords(const QVariantMap &values)
{
    QMap<QString, QString> words;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (it.key() == "enabled"_L1)
            words[it.key()] = it->toBool() ? u"true"_s : u"false"_s;
        else if (it.key() == "scale"_L1)
            words[it.key()] = number(it->toDouble());
        else if (it.key() == "position"_L1)
            words[it.key()] = u"[%1, %2]"_s.arg(it->toPoint().x()).arg(it->toPoint().y());
        else
            words[it.key()] = quoted(it->toString());
    }
    return words;
}

QString editUmbriel(const QString &source, const QString &section, const QString &name, const QVariantMap &values)
{
    QString text = source;
    const QString wanted = section.isEmpty() ? name : section;
    const QStringList screen { u"output"_s, wanted };
    const QMap<QString, QString> words = umbrielWords(values);
    for (auto it = words.cbegin(); it != words.cend(); ++it) {
        Toml toml(text);
        const QList<Line> lines = toml.lines();
        if (toml.failed)
            return {};
        const auto old = std::find_if(lines.begin(), lines.end(), [&](const Line &line) { return !line.section && line.path == screen + QStringList(it.key()); });
        if (old != lines.end()) {
            text.replace(old->value, old->end - old->value, it.value());
            continue;
        }
        auto after = std::find_if(lines.begin(), lines.end(), [&](const Line &line) { return line.section && line.path == screen; });
        const QString line = it.key() + u" = "_s + it.value();
        if (after == lines.end()) {
            if (!text.isEmpty() && !text.endsWith(u'\n'))
                text += u'\n';
            text += (text.isEmpty() ? u""_s : u"\n"_s) + u"[output."_s + umbrielKey(wanted) + u"]\n"_s + line + u'\n';
            continue;
        }
        QString indent;
        while (after + 1 != lines.end() && !(after + 1)->section) {
            ++after;
            if (after->inside)
                continue;
            const qsizetype from = text.lastIndexOf(u'\n', after->start) + 1;
            indent = text.mid(from, after->start - from);
        }
        // After the comment that ends the line.
        qsizetype end = text.indexOf(u'\n', after->end);
        end = end < 0 ? text.size() : end;
        text.insert(end, u'\n' + indent + line);
    }
    return text;
}

QString niriVrr(const QString &text, const QString &section)
{
    Kdl kdl(text);
    for (const Node &node : kdl.nodes(0))
        if (isScreen(node, { section }) && node.open >= 0) {
            for (const Node &child : kdl.nodes(node.open + 1))
                if (!child.ignored && child.name == "variable-refresh-rate"_L1)
                    return child.properties.value(u"on-demand"_s) == "true"_L1 ? u"demand"_s : u"on"_s;
            break;
        }
    return u"off"_s;
}

}
