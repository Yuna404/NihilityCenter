#include "screenfile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPoint>
#include <QRegularExpression>
#include <QSet>

#include <functional>

using namespace Qt::StringLiterals;

namespace {

QString readText(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

bool same(const QString &one, const QString &other)
{
    return one.compare(other, Qt::CaseInsensitive) == 0;
}

// The path of an included file: from the folder of the file that asks for it.
QString included(const QString &path, const QString &from)
{
    QString full = path;
    if (full == "~"_L1 || full.startsWith("~/"_L1))
        full.replace(0, 1, QDir::homePath());
    static const QRegularExpression variable(u"\\$(?:\\{(\\w+)\\}|(\\w+))"_s);
    for (auto match = variable.match(full); match.hasMatch(); match = variable.match(full, match.capturedStart() + 1))
        if (const QString name = match.captured(1) + match.captured(2); qEnvironmentVariableIsSet(name.toUtf8()))
            full.replace(match.capturedStart(), match.capturedLength(), qEnvironmentVariable(name.toUtf8()));
    return QDir::cleanPath(QFileInfo(from).dir().filePath(full));
}

QString number(double value)
{
    QString text = QString::number(value, 'f', 4);
    while (text.endsWith(u'0') && !text.endsWith(".0"_L1))
        text.chop(1);
    return text;
}

// ---- KDL ---- //

struct Node {
    QString name;
    QStringList arguments;
    QMap<QString, QString> properties;
    qsizetype start = 0;
    qsizetype end = 0;
    qsizetype open = -1; // the braces of its children
    qsizetype close = -1;
    bool ignored = false; // behind a /-
};

class Kdl {
public:
    explicit Kdl(const QString &text) : m_text(text) { }
    bool failed = false;

    // The nodes up to the end of the text, or to the brace that closes them.
    QList<Node> nodes(qsizetype from, qsizetype *stop = nullptr)
    {
        m_at = from;
        QList<Node> list;
        while (!failed) {
            blank(true);
            Node node;
            if (starts("/-")) {
                node.ignored = true;
                m_at += 2;
                blank(true);
            }
            if (m_at >= m_text.size() || m_text[m_at] == u'}')
                break;
            read(&node);
            list << node;
        }
        if (stop)
            *stop = m_at;
        return list;
    }

private:
    bool starts(const char *word) const { return QStringView(m_text).mid(m_at).startsWith(QLatin1StringView(word)); }

    void blank(bool lines)
    {
        while (m_at < m_text.size()) {
            const QChar sign = m_text[m_at];
            if (starts("//") && lines)
                while (m_at < m_text.size() && m_text[m_at] != u'\n')
                    ++m_at;
            else if (starts("/*")) {
                int depth = 0;
                do {
                    if (starts("/*") || starts("*/")) {
                        depth += starts("/*") ? 1 : -1;
                        m_at += 2;
                    } else
                        ++m_at;
                } while (depth > 0 && m_at < m_text.size());
                failed |= depth > 0;
            } else if (sign == u'\\' && !lines) { // the node goes on, on the next line
                while (m_at < m_text.size() && m_text[m_at] != u'\n')
                    ++m_at;
                ++m_at;
            } else if ((sign.isSpace() && (lines || sign != u'\n')) || (lines && sign == u';'))
                ++m_at;
            else
                break;
        }
    }

    // A word or a string.
    QString value()
    {
        QString out;
        if (starts("(")) { // the type of a value
            m_at = m_text.indexOf(u')', m_at) + 1;
            failed |= m_at == 0;
        }
        static const QRegularExpression raw(u"\\Gr(#*)\""_s);
        if (const auto match = raw.match(m_text, m_at); match.hasMatch()) {
            const qsizetype from = match.capturedEnd();
            const qsizetype to = m_text.indexOf(u'"' + match.captured(1), from);
            failed |= to < 0;
            m_at = to < 0 ? m_text.size() : to + 1 + match.capturedLength(1);
            return m_text.mid(from, to - from);
        }
        if (starts("\"")) {
            for (++m_at; m_at < m_text.size() && m_text[m_at] != u'"'; ++m_at) {
                if (m_text[m_at] == u'\\')
                    ++m_at;
                if (m_at < m_text.size())
                    out += m_text[m_at];
            }
            failed |= m_at++ >= m_text.size();
            return out;
        }
        while (m_at < m_text.size() && !m_text[m_at].isSpace() && !u"{}()<>;=,\"\\"_s.contains(m_text[m_at]) && !starts("//") && !starts("/*"))
            out += m_text[m_at++];
        failed |= out.isEmpty();
        return out;
    }

    void read(Node *node)
    {
        node->start = m_at;
        node->name = value();
        node->end = m_at;
        while (!failed) {
            blank(false);
            bool ignored = false;
            if (starts("/-")) {
                ignored = true;
                m_at += 2;
                blank(false);
            }
            if (m_at >= m_text.size() || starts("\n") || starts(";") || starts("}") || starts("//"))
                return;
            if (starts("{")) {
                const qsizetype open = m_at;
                qsizetype close = 0;
                nodes(open + 1, &close);
                failed |= close >= m_text.size();
                m_at = close + 1;
                if (!ignored) {
                    node->open = open;
                    node->close = close;
                }
            } else {
                const QString word = value();
                if (starts("=")) {
                    ++m_at;
                    const QString content = value();
                    if (!ignored)
                        node->properties.insert(word, content);
                } else if (!ignored)
                    node->arguments << word;
            }
            node->end = m_at;
        }
    }

    const QString &m_text;
    qsizetype m_at = 0;
};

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

QString quoted(const QString &text)
{
    QString out = text;
    return u'"' + out.replace(u'\\', u"\\\\"_s).replace(u'"', u"\\\""_s) + u'"';
}

// ---- TOML ---- //

struct Line {
    QStringList path; // with the names of the section
    bool section = false;
    qsizetype start = 0;
    qsizetype value = 0;
    qsizetype end = 0; // of the value, or of the brackets of the section
};

class Toml {
public:
    explicit Toml(const QString &text) : m_text(text) { }
    bool failed = false;

    QList<Line> lines()
    {
        QList<Line> list;
        QStringList section;
        while (!failed) {
            while (m_at < m_text.size() && (m_text[m_at].isSpace() || m_text[m_at] == u'#'))
                m_text[m_at] == u'#' ? comment() : void(++m_at);
            if (m_at >= m_text.size())
                break;
            Line line;
            line.start = m_at;
            if (m_text[m_at] == u'[') {
                const int brackets = m_text.mid(m_at, 2) == "[["_L1 ? 2 : 1;
                m_at += brackets;
                section = key();
                failed |= m_text.mid(m_at, brackets) != u"]]"_s.left(brackets);
                m_at += brackets;
                if (brackets == 2)
                    section.prepend(u"[]"_s); // the lists of sections are never the ones of a screen
                line.section = true;
                line.path = section;
            } else {
                line.path = section + key();
                failed |= m_at >= m_text.size() || m_text[m_at] != u'=';
                ++m_at;
                spaces();
                line.value = m_at;
                value();
            }
            line.end = m_at;
            while (line.end > line.start && m_text[line.end - 1].isSpace())
                --line.end;
            list << line;
        }
        return list;
    }

private:
    void comment()
    {
        while (m_at < m_text.size() && m_text[m_at] != u'\n')
            ++m_at;
    }
    void spaces()
    {
        while (m_at < m_text.size() && (m_text[m_at] == u' ' || m_text[m_at] == u'\t'))
            ++m_at;
    }
    QString string()
    {
        const QChar quote = m_text[m_at];
        const QString triple(3, quote);
        const bool large = m_text.mid(m_at, 3) == triple;
        m_at += large ? 3 : 1;
        QString out;
        while (m_at < m_text.size()) {
            if (large ? m_text.mid(m_at, 3) == triple : m_text[m_at] == quote) {
                m_at += large ? 3 : 1;
                while (large && m_at < m_text.size() && m_text[m_at] == quote) // up to two more belong to the text
                    ++m_at;
                return out;
            }
            if (quote == u'"' && m_text[m_at] == u'\\')
                ++m_at;
            if (m_at < m_text.size())
                out += m_text[m_at++];
        }
        failed = true;
        return out;
    }
    QStringList key()
    {
        QStringList parts;
        while (!failed) {
            spaces();
            if (m_at < m_text.size() && (m_text[m_at] == u'"' || m_text[m_at] == u'\''))
                parts << string();
            else {
                QString word;
                while (m_at < m_text.size() && (m_text[m_at].isLetterOrNumber() || m_text[m_at] == u'_' || m_text[m_at] == u'-'))
                    word += m_text[m_at++];
                failed |= word.isEmpty();
                parts << word;
            }
            spaces();
            if (m_at >= m_text.size() || m_text[m_at] != u'.')
                break;
            ++m_at;
        }
        return parts;
    }
    void value()
    {
        int depth = 0;
        while (m_at < m_text.size() && !failed) {
            const QChar sign = m_text[m_at];
            if (sign == u'"' || sign == u'\'')
                string();
            else if (sign == u'#') {
                if (depth == 0)
                    return;
                comment();
            } else if (sign == u'\n' && depth == 0)
                return;
            else {
                depth += sign == u'[' || sign == u'{' ? 1 : sign == u']' || sign == u'}' ? -1 : 0;
                ++m_at;
            }
        }
        failed |= depth != 0;
    }

    const QString &m_text;
    qsizetype m_at = 0;
};

// The files, in the order Umbriel puts them together: the last one wins.
void umbrielFiles(const QString &path, QSet<QString> *seen, QStringList *list)
{
    const QString real = QFileInfo(path).canonicalFilePath();
    if (real.isEmpty() || seen->contains(real) || seen->size() > 100)
        return;
    seen->insert(real);
    const QString text = readText(path);
    Toml toml(text);
    const QList<Line> lines = toml.lines();
    static const QRegularExpression entry(u"#[^\\n]*|\"([^\"\\n]*)\"|'([^'\\n]*)'"_s);
    for (const QStringList &where : { QStringList { u"include"_s, u"files"_s }, QStringList { u"include"_s, u"optional"_s, u"files"_s } })
        for (const Line &line : lines)
            if (!line.section && line.path == where)
                for (const auto &match : entry.globalMatch(text.mid(line.value, line.end - line.value)))
                    if (const QString file = match.captured(1) + match.captured(2); !file.isEmpty())
                        umbrielFiles(included(file, path), seen, list);
    *list << path;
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
    QStringList files;
    QSet<QString> seen;
    umbrielFiles(root, &seen, &files);

    QMap<QString, QPair<QString, QString>> found; // name: file, section
    for (const QString &file : std::as_const(files)) {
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
    for (const QString &file : std::as_const(files))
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

QString umbrielKey(const QString &name)
{
    static const QRegularExpression bare(u"^[A-Za-z0-9_-]+$"_s);
    return bare.match(name).hasMatch() ? name : quoted(name);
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
