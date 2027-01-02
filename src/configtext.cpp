#include "configtext.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace ConfigText {

QString readText(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

bool writeText(const QString &path, const QString &text)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) >= 0 && file.commit();
}

bool writable(const QString &path)
{
    const QFileInfo file(path);
    if (!file.exists())
        return !QFileInfo::exists(file.path()) || QFileInfo(file.path()).isWritable();
    const QString real = file.canonicalFilePath();
    return file.isWritable() && QFileInfo(QFileInfo(real).path()).isWritable() && !real.startsWith("/nix/store/"_L1);
}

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

QString quoted(const QString &text)
{
    QString out = text;
    out.replace(u'\\', u"\\\\"_s).replace(u'"', u"\\\""_s).replace(u'\n', u"\\n"_s).replace(u'\t', u"\\t"_s);
    return u'"' + out + u'"';
}

QString umbrielKey(const QString &name)
{
    static const QRegularExpression bare(u"^[A-Za-z0-9_-]+$"_s);
    return bare.match(name).hasMatch() ? name : quoted(name);
}

QString root(bool niri)
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return folder + (niri ? u"/niri/config.kdl"_s : u"/umbriel/config.toml"_s);
}

QString seed(bool niri)
{
    const QString name = niri ? u"/etc/niri/config.kdl"_s : QStandardPaths::locate(QStandardPaths::GenericConfigLocation, u"umbriel/config.toml"_s);
    const QString shared = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"umbriel/config.toml"_s);
    const QString source = QFileInfo::exists(name) ? name : niri ? QString() : shared;
    if (source.isEmpty())
        return {};
    return niri ? u"include \"%1\"\n"_s.arg(source) : u"[include]\nfiles = [\"%1\"]\n"_s.arg(source);
}

// ---- KDL ---- //

QList<Node> Kdl::nodes(qsizetype from, qsizetype *stop)
{
    m_at = from;
    const Depth depth(&m_depth, &failed);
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

void Kdl::blank(bool lines)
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
QString Kdl::value()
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
            if (m_text[m_at] == u'\\' && m_at + 1 < m_text.size()) {
                ++m_at;
                out += m_text[m_at] == u'n' ? u'\n' : m_text[m_at] == u't' ? u'\t' : m_text[m_at];
            } else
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

void Kdl::read(Node *node)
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
            const qsizetype from = m_at;
            const QString word = value();
            if (starts("=")) {
                ++m_at;
                const QString content = value();
                if (!ignored)
                    node->properties.insert(word, content);
            } else if (!ignored) {
                node->arguments << word;
                node->places << qMakePair(from, m_at);
            }
        }
        node->end = m_at;
    }
}

// ---- TOML ---- //

QList<Line> Toml::lines()
{
    QList<Line> list;
    Line section;
    QMap<QStringList, int> counts; // the lists of sections, and the one that is open
    while (!failed) {
        blank();
        if (m_at >= m_text.size())
            break;
        Line line;
        line.start = m_at;
        if (m_text[m_at] == u'[') {
            const int brackets = m_text.mid(m_at, 2) == "[["_L1 ? 2 : 1;
            m_at += brackets;
            line.path = key();
            failed |= m_text.mid(m_at, brackets) != u"]]"_s.left(brackets);
            m_at += brackets;
            if (brackets == 2) {
                line.index = counts.contains(line.path) ? counts[line.path] + 1 : 0;
                counts[line.path] = line.index;
                line.path.prepend(u"[]"_s);
            } else
                for (auto it = counts.cbegin(); it != counts.cend(); ++it) // a section of the last one of a list
                    if (line.path.size() > it.key().size() && line.path.first(it.key().size()) == it.key()) {
                        line.index = it.value();
                        line.path.prepend(u"[]"_s);
                        break;
                    }
            line.section = true;
            line.header = line.path.size();
            section = line;
            line.end = m_at;
            list << line;
            continue;
        }
        line.path = section.path + key();
        line.index = section.index;
        line.header = section.path.size();
        failed |= m_at >= m_text.size() || m_text[m_at] != u'=';
        ++m_at;
        spaces();
        line.value = m_at;
        QList<Line> inside;
        value(&inside, line);
        // A file cut in the middle: its end is the limit.
        failed |= m_at <= line.value;
        line.end = m_at = std::min(m_at, m_text.size());
        while (line.end > line.start && m_text[line.end - 1].isSpace())
            --line.end;
        list << line << inside;
    }
    return list;
}

void Toml::comment()
{
    while (m_at < m_text.size() && m_text[m_at] != u'\n')
        ++m_at;
}

void Toml::spaces()
{
    while (m_at < m_text.size() && (m_text[m_at] == u' ' || m_text[m_at] == u'\t'))
        ++m_at;
}

void Toml::blank()
{
    while (m_at < m_text.size() && (m_text[m_at].isSpace() || m_text[m_at] == u'#'))
        m_text[m_at] == u'#' ? comment() : void(++m_at);
}

QString Toml::string()
{
    const QChar quote = m_text[m_at];
    const QString triple(3, quote);
    const bool large = m_text.mid(m_at, 3) == triple;
    m_at += large ? 3 : 1;
    if (large && m_at < m_text.size() && m_text[m_at] == u'\n')
        ++m_at;
    QString out;
    while (m_at < m_text.size()) {
        if (large ? m_text.mid(m_at, 3) == triple : m_text[m_at] == quote) {
            m_at += large ? 3 : 1;
            while (large && m_at < m_text.size() && m_text[m_at] == quote) { // up to two more belong to the text
                out += quote;
                ++m_at;
            }
            return out;
        }
        if (quote == u'"' && m_text[m_at] == u'\\' && m_at + 1 < m_text.size()) {
            const QChar sign = m_text[++m_at];
            ++m_at;
            if (sign == u'u' || sign == u'U') {
                const int size = sign == u'u' ? 4 : 8;
                const char32_t code = m_text.mid(m_at, size).toUInt(nullptr, 16);
                out += QString::fromUcs4(&code, 1);
                m_at += size;
            } else if (large && sign.isSpace()) // the line goes on, on the next one
                while (m_at < m_text.size() && m_text[m_at].isSpace())
                    ++m_at;
            else
                out += sign == u'n' ? u'\n' : sign == u't' ? u'\t' : sign == u'r' ? u'\r' : sign == u'b' ? u'\b' : sign == u'f' ? u'\f' : sign == u'e' ? QChar(0x1b) : sign;
            continue;
        }
        out += m_text[m_at++];
    }
    failed = true;
    return out;
}

QStringList Toml::key()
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

// Goes over a value. The settings of a table between braces are given too.
void Toml::value(QList<Line> *inside, const Line &parent)
{
    const Depth depths(&m_depth, &failed);
    if (inside && m_at < m_text.size() && m_text[m_at] == u'{') {
        ++m_at;
        while (!failed) {
            blank();
            if (m_at < m_text.size() && m_text[m_at] == u',') {
                ++m_at;
                continue;
            }
            if (m_at >= m_text.size() || m_text[m_at] == u'}')
                break;
            Line line = parent;
            line.inside = true;
            line.start = m_at;
            line.path = parent.path + key();
            failed |= m_at >= m_text.size() || m_text[m_at] != u'=';
            ++m_at;
            spaces();
            line.value = m_at;
            QList<Line> deeper;
            value(&deeper, line);
            failed |= m_at <= line.value;
            line.end = m_at = std::min(m_at, m_text.size());
            while (line.end > line.start && m_text[line.end - 1].isSpace())
                --line.end;
            *inside << line << deeper;
        }
        failed |= m_at >= m_text.size();
        ++m_at;
        return;
    }
    int depth = 0;
    while (m_at < m_text.size() && !failed) {
        const QChar sign = m_text[m_at];
        if (sign == u'"' || sign == u'\'')
            string();
        else if (sign == u'#') {
            if (depth == 0)
                return;
            comment();
        } else if (depth == 0 && (sign == u'\n' || (parent.inside && (sign == u',' || sign == u'}'))))
            return;
        else {
            depth += sign == u'[' || sign == u'{' ? 1 : sign == u']' || sign == u'}' ? -1 : 0;
            ++m_at;
        }
    }
    failed |= depth != 0;
}

QVariant Toml::content()
{
    const Depth depth(&m_depth, &failed);
    blank();
    if (m_at >= m_text.size())
        return {};
    const QChar sign = m_text[m_at];
    if (sign == u'"' || sign == u'\'')
        return string();
    if (sign == u'[' || sign == u'{') {
        const QChar close = sign == u'[' ? u']' : u'}';
        QVariantList list;
        QVariantMap map;
        ++m_at;
        while (!failed) {
            blank();
            if (m_at >= m_text.size())
                failed = true;
            else if (m_text[m_at] == close)
                break;
            else if (m_text[m_at] == u',')
                ++m_at;
            else if (sign == u'[')
                list << content();
            else {
                const QString name = key().join(u'.');
                failed |= m_at >= m_text.size() || m_text[m_at] != u'=';
                ++m_at;
                map[name] = content();
            }
        }
        ++m_at;
        return sign == u'[' ? QVariant(list) : QVariant(map);
    }
    const qsizetype from = m_at;
    while (m_at < m_text.size() && !m_text[m_at].isSpace() && !u",]}#"_s.contains(m_text[m_at]))
        ++m_at;
    QString word = m_text.mid(from, m_at - from);
    failed |= word.isEmpty();
    if (word == "true"_L1 || word == "false"_L1)
        return word == "true"_L1;
    word.remove(u'_');
    bool whole = false;
    if (const qlonglong number = word.toLongLong(&whole, 0); whole)
        return number;
    bool decimal = false;
    const double number = word.toDouble(&decimal);
    return decimal ? QVariant(number) : QVariant(word);
}

QVariant Toml::read(const QString &value)
{
    Toml toml(value);
    const QVariant content = toml.content();
    return toml.failed ? QVariant() : content;
}

QList<QPair<qsizetype, qsizetype>> Toml::items(const QString &text, qsizetype from)
{
    QList<QPair<qsizetype, qsizetype>> list;
    Toml toml(text);
    toml.m_at = from + 1;
    while (!toml.failed) {
        toml.blank();
        if (toml.m_at >= text.size() || text[toml.m_at] == u']')
            break;
        if (text[toml.m_at] == u',') {
            ++toml.m_at;
            continue;
        }
        const qsizetype start = toml.m_at;
        toml.content();
        list << qMakePair(start, toml.m_at);
    }
    return list;
}

static void addUmbriel(const QString &path, QSet<QString> *seen, QStringList *list)
{
    const QString real = QFileInfo(path).canonicalFilePath();
    if (real.isEmpty() || seen->contains(real) || seen->size() > 100)
        return;
    seen->insert(real);
    const QString text = readText(path);
    const QList<Line> lines = Toml(text).lines();
    for (const QStringList &where : { QStringList { u"include"_s, u"files"_s }, QStringList { u"include"_s, u"optional"_s, u"files"_s } })
        for (const Line &line : lines)
            if (!line.section && line.path == where)
                for (const QVariant &file : Toml::read(text.mid(line.value, line.end - line.value)).toList())
                    addUmbriel(included(file.toString(), path), seen, list);
    *list << path;
}

QStringList umbrielFiles(const QString &root)
{
    QStringList files;
    QSet<QString> seen;
    addUmbriel(root, &seen, &files);
    return files;
}

}
