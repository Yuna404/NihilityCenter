#include "flakefile.h"

#include <QList>
#include <QRegularExpression>

#include <algorithm>
#include <functional>

using namespace Qt::StringLiterals;

namespace {

bool isWord(QChar c)
{
    return c.isLetterOrNumber() || c == u'_' || c == u'-' || c == u'\'';
}

// ---- Comments And Strings ---- //

// Copies the file with the comments and the strings hidden, so that a bracket inside them
// is never counted. The positions stay the same as in the real text.
class Mask {
public:
    explicit Mask(const QString &text) : m_text(text), m_mask(text) { valid = code(0) == text.size(); }
    QString mask() const { return m_mask; }
    bool valid = false;

private:
    bool at(qsizetype i, QStringView word) const { return QStringView(m_text).sliced(i).startsWith(word); }
    void hide(qsizetype from, qsizetype to, QChar with)
    {
        for (qsizetype i = from; i < std::min(to, m_text.size()); ++i)
            if (m_text[i] != u'\n')
                m_mask[i] = with;
    }

    // Reads code until the end, or until the bracket that closes a ${ }.
    qsizetype code(qsizetype i, bool inside = false)
    {
        int depth = 0;
        while (i < m_text.size()) {
            const QChar c = m_text[i];
            if (c == u'#') {
                qsizetype end = m_text.indexOf(u'\n', i);
                end = end < 0 ? m_text.size() : end;
                hide(i, end, u' ');
                i = end;
            } else if (at(i, u"/*")) {
                qsizetype end = m_text.indexOf("*/"_L1, i + 2);
                if (end < 0)
                    return -1;
                hide(i, end + 2, u' ');
                i = end + 2;
            } else if (c == u'"') {
                if ((i = string(i)) < 0)
                    return -1;
            } else if (at(i, u"''") && (i == 0 || !isWord(m_text[i - 1]))) {
                if ((i = longString(i)) < 0)
                    return -1;
            } else {
                if (c == u'{')
                    ++depth;
                if (c == u'}' && --depth < 0)
                    return inside ? i : -1;
                ++i;
            }
        }
        return inside ? -1 : i;
    }

    qsizetype string(qsizetype start)
    {
        qsizetype i = start + 1;
        while (i < m_text.size()) {
            if (m_text[i] == u'\\') {
                i += 2;
            } else if (at(i, u"${")) {
                if ((i = code(i + 2, true)) < 0)
                    return -1;
                ++i;
            } else if (m_text[i] == u'"') {
                hide(start + 1, i, u's');
                return i + 1;
            } else {
                ++i;
            }
        }
        return -1;
    }

    qsizetype longString(qsizetype start)
    {
        qsizetype i = start + 2;
        while (i < m_text.size()) {
            if (at(i, u"'''") || at(i, u"''$")) {
                i += 3;
            } else if (at(i, u"''\\")) {
                i += 4;
            } else if (at(i, u"''")) {
                hide(start, i + 2, u's');
                return i + 2;
            } else if (at(i, u"${")) {
                if ((i = code(i + 2, true)) < 0)
                    return -1;
                ++i;
            } else {
                ++i;
            }
        }
        return -1;
    }

    const QString &m_text;
    QString m_mask;
};

// ---- Reading ---- //

qsizetype skipSpaces(const QString &mask, qsizetype i)
{
    while (i < mask.size() && mask[i].isSpace())
        ++i;
    return i;
}

// The position of the bracket that closes the one at "open".
qsizetype closing(const QString &mask, qsizetype open)
{
    QString waiting;
    for (qsizetype i = open; i < mask.size(); ++i) {
        const QChar c = mask[i];
        if (c == u'{' || c == u'[' || c == u'(') {
            waiting += c == u'{' ? u'}' : c == u'[' ? u']' : u')';
        } else if (c == u'}' || c == u']' || c == u')') {
            if (waiting.isEmpty() || waiting.back() != c)
                return -1;
            waiting.chop(1);
            if (waiting.isEmpty())
                return i;
        }
    }
    return -1;
}

QString wordAt(const QString &mask, qsizetype i)
{
    if (i > 0 && (isWord(mask[i - 1]) || mask[i - 1] == u'.'))
        return {};
    qsizetype end = i;
    while (end < mask.size() && isWord(mask[end]))
        ++end;
    return mask.sliced(i, end - i);
}

// The first "wanted" that is not inside brackets, nor inside a "let ... in" or a "with ...;".
qsizetype findOutside(const QString &mask, qsizetype from, qsizetype to, QChar wanted)
{
    int lets = 0;
    int prefixes = 0;
    for (qsizetype i = from; i < to; ++i) {
        const QChar c = mask[i];
        if (c == wanted && lets == 0 && (c != u';' || prefixes == 0))
            return i;
        if (c == u';' && lets == 0 && prefixes > 0)
            --prefixes;
        if (c == u'{' || c == u'[' || c == u'(') {
            i = closing(mask, i);
            if (i < 0)
                return -1;
            continue;
        }
        const QString word = wordAt(mask, i);
        if (word == "let"_L1)
            ++lets;
        else if (word == "in"_L1)
            --lets;
        else if (lets == 0 && (word == "with"_L1 || word == "assert"_L1))
            ++prefixes;
        if (!word.isEmpty())
            i += word.size() - 1;
    }
    return -1;
}

// One "name = value;" of a set.
struct Binding {
    QString name;
    qsizetype start = 0;
    qsizetype value = 0;
    qsizetype end = 0; // the semicolon
};

bool readBindings(const QString &text, const QString &mask, qsizetype open, QList<Binding> &list)
{
    const qsizetype close = closing(mask, open);
    if (close < 0)
        return false;
    qsizetype i = skipSpaces(mask, open + 1);
    while (i < close) {
        const qsizetype end = findOutside(mask, i, close, u';');
        if (end < 0)
            return false;
        if (wordAt(mask, i) != "inherit"_L1) {
            const qsizetype equal = mask.indexOf(u'=', i);
            if (equal < 0 || equal > end)
                return false;
            QString name = text.sliced(i, equal - i).simplified();
            name.remove(u'"');
            list.append({ name, i, skipSpaces(mask, equal + 1), end });
        }
        i = skipSpaces(mask, end + 1);
    }
    return true;
}

// ---- Writing ---- //

struct Insertion {
    qsizetype position;
    QString text;
};

qsizetype lineStart(const QString &text, qsizetype i)
{
    return i == 0 ? 0 : text.lastIndexOf(u'\n', i - 1) + 1;
}

QString indentAt(const QString &text, qsizetype i)
{
    const qsizetype start = lineStart(text, i);
    qsizetype end = start;
    while (end < text.size() && (text[end] == u' ' || text[end] == u'\t'))
        ++end;
    return text.sliced(start, end - start);
}

bool aloneOnLine(const QString &text, qsizetype i)
{
    return text.sliced(lineStart(text, i), i - lineStart(text, i)).trimmed().isEmpty();
}

// Adds lines at the end of a set or a list, with the indentation of what is already there.
Insertion beforeClosing(const QString &text, const QString &mask, qsizetype open, qsizetype close,
    const std::function<QString(const QString &)> &lines, const QString &inlineText)
{
    if (!aloneOnLine(text, close))
        return { close, (text[close - 1].isSpace() ? QString() : u" "_s) + inlineText + u' ' };
    const qsizetype first = skipSpaces(mask, open + 1);
    const QString indent = first < close && aloneOnLine(text, first) ? indentAt(text, first) : indentAt(text, close) + u"  "_s;
    return { lineStart(text, close), lines(indent) };
}

} // namespace

// ---- Public ---- //

QString FlakeFile::quoted(const QString &text)
{
    QString safe = text;
    safe.replace(u'\\', "\\\\"_L1).replace(u'"', "\\\""_L1).replace("${"_L1, "\\${"_L1);
    return u'"' + safe + u'"';
}

QString FlakeFile::inputLines(const Request &request, const QString &indent)
{
    QString lines = indent + u"nihility-center = {\n"_s + indent + u"  url = "_s + quoted(request.url) + u";\n"_s;
    if (!request.nixpkgs.isEmpty())
        lines += indent + u"  inputs.nixpkgs.follows = "_s + quoted(request.nixpkgs) + u";\n"_s;
    return lines + indent + u"};\n"_s;
}

bool FlakeFile::mentions(const QString &text, const QString &word)
{
    // Without the comments, but with the strings: a path or an address counts.
    const Mask file(text);
    const QString mask = file.mask();
    for (qsizetype i = text.indexOf(word); i >= 0; i = text.indexOf(word, i + 1))
        if (!mask[i].isSpace())
            return true;
    return false;
}

FlakeFile::Answer FlakeFile::addStore(const QString &text, const Request &request)
{
    const Mask file(text);
    const QString mask = file.mask();
    const qsizetype root = skipSpaces(mask, 0);
    QList<Binding> top;
    if (!file.valid || root >= mask.size() || mask[root] != u'{' || !readBindings(text, mask, root, top))
        return { {}, u"syntax"_s };

    QList<Insertion> insertions;
    const auto named = [&](const QString &name) {
        return std::find_if(top.cbegin(), top.cend(), [&](const Binding &item) { return item.name == name; });
    };
    const auto outputs = named(u"outputs"_s);
    if (outputs == top.cend())
        return { {}, u"outputs"_s };

    // ---- Input ---- //
    if (const auto inputs = named(u"inputs"_s); inputs != top.cend()) {
        const qsizetype open = inputs->value;
        const qsizetype close = mask[open] == u'{' ? closing(mask, open) : -1;
        if (close < 0 || skipSpaces(mask, close + 1) != inputs->end)
            return { {}, u"inputs"_s };
        const auto lines = [&](const QString &indent) { return u'\n' + inputLines(request, indent); };
        insertions << beforeClosing(text, mask, open, close, lines, inputLines(request, {}).simplified());
    } else {
        const Binding *last = nullptr;
        for (const Binding &item : std::as_const(top))
            if (item.name.startsWith("inputs."_L1))
                last = &item;
        const qsizetype place = last ? last->end + 1 : outputs->start;
        const QString indent = indentAt(text, last ? last->start : outputs->start);
        const QString lines = indent + u"inputs."_s + inputLines(request, indent).sliced(indent.size()).chopped(1);
        insertions << (last ? Insertion { place, u'\n' + lines } : Insertion { place, lines.sliced(indent.size()) + u"\n\n"_s + indent });
    }

    // ---- Argument ---- //
    // The store is read from the name after the @, or becomes a new argument.
    QString store = u"nihility-center"_s;
    qsizetype i = outputs->value;
    QString whole;
    if (mask[i] != u'{') {
        whole = wordAt(mask, i);
        i = skipSpaces(mask, i + whole.size());
        if (whole.isEmpty() || i >= mask.size() || (mask[i] != u':' && mask[i] != u'@'))
            return { {}, u"outputs"_s };
        if (mask[i] == u'@')
            i = skipSpaces(mask, i + 1);
    }
    if (mask[i] == u'{') {
        const qsizetype open = i;
        const qsizetype close = closing(mask, open);
        i = close < 0 ? mask.size() : skipSpaces(mask, close + 1);
        if (i < mask.size() && mask[i] == u'@') {
            i = skipSpaces(mask, i + 1);
            whole = wordAt(mask, i);
            i = skipSpaces(mask, i + whole.size());
        }
        if (i >= mask.size() || mask[i] != u':')
            return { {}, u"outputs"_s };

        const qsizetype dots = mask.indexOf("..."_L1, open);
        const bool open_ended = dots > 0 && dots < close;
        if (whole.isEmpty() || !open_ended) {
            whole.clear();
            if (open_ended) {
                insertions << Insertion { dots, aloneOnLine(text, dots) ? store + u",\n"_s + indentAt(text, dots) : store + u", "_s };
            } else {
                qsizetype last = close - 1;
                while (last > open && mask[last].isSpace())
                    --last;
                if (last == open)
                    insertions << Insertion { open + 1, u' ' + store };
                else if (mask[last] != u',')
                    insertions << Insertion { last + 1, u", "_s + store };
                else if (aloneOnLine(text, close))
                    insertions << Insertion { last + 1, u'\n' + indentAt(text, last) + store + u',' };
                else
                    insertions << Insertion { last + 1, u' ' + store };
            }
        }
    }
    if (!whole.isEmpty())
        store = whole + u"."_s + store;

    // ---- Modules ---- //
    // The nixosSystem of this computer, found by its name.
    static const QRegularExpression call(u"(?<![A-Za-z0-9_'-])nixosSystem(?![A-Za-z0-9_'-])"_s);
    struct Place {
        qsizetype open;
        qsizetype close;
        bool mine;
    };
    QList<Place> places;
    int calls = 0;
    for (auto it = call.globalMatch(mask, i); it.hasNext();) {
        const QRegularExpressionMatch found = it.next();
        qsizetype open = skipSpaces(mask, found.capturedEnd());
        if (wordAt(mask, open) == "rec"_L1)
            open = skipSpaces(mask, open + 3);
        // "inherit (nixpkgs.lib) nixosSystem;" is only a name, not a computer.
        if (open < mask.size() && (mask[open] == u';' || mask[open] == u'='))
            continue;
        ++calls;
        QList<Binding> options;
        if (open >= mask.size() || mask[open] != u'{' || !readBindings(text, mask, open, options))
            continue;
        const auto modules = std::find_if(options.cbegin(), options.cend(), [](const Binding &item) { return item.name == "modules"_L1; });
        if (modules == options.cend())
            continue;
        const qsizetype list = findOutside(mask, modules->value, modules->end, u'[');
        if (list < 0)
            continue;

        // The name before the last "=": nixosConfigurations.pc = nixpkgs.lib.nixosSystem
        qsizetype equal = found.capturedStart() - 1;
        while (equal > 0 && !u"=;{[(:"_s.contains(mask[equal]))
            --equal;
        QString name;
        if (mask[equal] == u'=') {
            qsizetype start = equal - 1;
            while (start > 0 && !u";{}"_s.contains(mask[start]))
                --start;
            name = text.sliced(start + 1, equal - start - 1);
            // Only the end counts: the comments and "let" can be in front of it.
            static const QRegularExpression tail(u"(?:\"([^\"]*)\"|([A-Za-z0-9_'-]+))\\s*$"_s);
            const QRegularExpressionMatch match = tail.match(name);
            name = match.captured(1) + match.captured(2);
        }
        places.append({ list, closing(mask, list), name == request.host });
    }
    const Place *place = nullptr;
    int mine = 0;
    for (const Place &item : std::as_const(places))
        if (item.mine) {
            place = &item;
            ++mine;
        }
    // A computer without a clear name is fine when it is the only one.
    if (!place && request.onlyHost && calls == 1 && places.size() == 1)
        place = &places.first();
    if (!place || mine > 1 || place->close < 0)
        return { {}, u"modules"_s };
    const auto lines = [&](const QString &indent) {
        return indent + store + u".nixosModules.default\n"_s + indent + u'(' + store + u".lib.fromList ./nihility-center.json)\n"_s + indent + u"./nihility-center.nix\n"_s;
    };
    insertions << beforeClosing(text, mask, place->open, place->close, lines, store + u".nixosModules.default ("_s + store + u".lib.fromList ./nihility-center.json) ./nihility-center.nix"_s);

    // ---- Result ---- //
    // From the end, so that the positions stay right.
    std::sort(insertions.begin(), insertions.end(), [](const Insertion &a, const Insertion &b) { return a.position > b.position; });
    QString result = text;
    for (const Insertion &item : std::as_const(insertions))
        result.insert(item.position, item.text);
    return { result, {} };
}
