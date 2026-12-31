#include "ansitext.h"

#include <QColor>
#include <QRegularExpression>
#include <QStringList>

using namespace Qt::StringLiterals;

namespace {

QString span(const QString &text, const QString &color, bool bold)
{
    if (text.isEmpty() || (color.isEmpty() && !bold))
        return text.toHtmlEscaped();
    return u"<span style=\""_s + (color.isEmpty() ? QString() : u"color:"_s + color + u';') + (bold ? u"font-weight:bold;"_s : QString()) + u"\">"_s
        + text.toHtmlEscaped() + u"</span>"_s;
}

// The codes between "ESC[" and "m".
void follow(const QString &codes, const QStringList &palette, QString &color, bool &bold)
{
    const QStringList parts = codes.split(u';');
    for (qsizetype i = 0; i < parts.size(); ++i) {
        const int code = parts[i].toInt();
        if (code == 0) {
            color.clear();
            bold = false;
        } else if (code == 1 || code == 22) {
            bold = code == 1;
        } else if (code == 39) {
            color.clear();
        } else if (code >= 30 && code <= 37) {
            color = palette[code - 30];
        } else if (code >= 90 && code <= 97) {
            color = palette[code - 82];
        } else if (code == 38 || code == 48) {
            // "38;5;n" is a number, "38;2;r;g;b" a color. 48 is the background: it stays the one of the console.
            const bool number = parts.value(i + 1) == "5"_L1;
            const int n = parts.value(i + 2).toInt();
            if (code == 38 && number)
                color = n >= 0 && n < 16 ? palette[n] : QString();
            else if (code == 38)
                color = QColor(qBound(0, n, 255), qBound(0, parts.value(i + 3).toInt(), 255), qBound(0, parts.value(i + 4).toInt(), 255)).name();
            i += number ? 2 : 4;
        }
    }
}

} // namespace

QString AnsiText::html(const QString &text, const QVariantMap &colors)
{
    static const QRegularExpression escape(u"\x1b\\[([0-9;?]*)([A-Za-z])"_s);
    static const QRegularExpression named(u"^([\\w.+-]+> ?)"_s);
    static const QRegularExpression wrong(u"^\\s*(error|fatal|failed)\\b"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression careful(u"^\\s*(evaluation )?warning\\b"_s, QRegularExpression::CaseInsensitiveOption);
    const QStringList palette = colors[u"palette"_s].toStringList();
    if (palette.size() != 16)
        return span(text, {}, false);
    QStringList lines;
    QString color;
    bool bold = false;
    for (QString line : text.split(u'\n')) {
        QString out;
        // "firefox-140.0> ..." says which build writes.
        if (const QRegularExpressionMatch match = named.match(line); match.hasMatch()) {
            out = span(match.captured(1), palette[4], false);
            line.remove(0, match.capturedLength());
        }
        QString plain = line;
        plain.remove(escape);
        const bool painted = plain.size() != line.size() || !color.isEmpty();
        if (!painted) {
            out += span(line, wrong.match(line).hasMatch() ? palette[1] : careful.match(line).hasMatch() ? palette[3] : line.startsWith("nihility-center"_L1) ? palette[2] : QString(), bold);
        } else {
            qsizetype start = 0;
            for (const QRegularExpressionMatch &match : escape.globalMatch(line)) {
                out += span(line.sliced(start, match.capturedStart() - start), color, bold);
                start = match.capturedEnd();
                if (match.captured(2) == "m"_L1)
                    follow(match.captured(1), palette, color, bold);
            }
            out += span(line.sliced(start), color, bold);
        }
        lines << out;
    }
    return u"<div style=\"white-space:pre-wrap\">"_s + lines.join("<br/>"_L1) + u"</div>"_s;
}

QVariantMap AnsiText::palette(const QString &file)
{
    static const QRegularExpression line(u"^\\s*(background|foreground|palette)\\s*=\\s*(?:(\\d+)\\s*=\\s*)?#?([0-9a-fA-F]{6})\\s*$"_s, QRegularExpression::MultilineOption);
    QVariantMap colors;
    QStringList palette(16);
    for (const QRegularExpressionMatch &match : line.globalMatch(file)) {
        const QString color = u'#' + match.captured(3);
        if (match.captured(1) != "palette"_L1)
            colors[match.captured(1)] = color;
        else if (const int n = match.captured(2).toInt(); !match.captured(2).isEmpty() && n < 16)
            palette[n] = color;
    }
    if (colors.size() != 2 || palette.contains(QString()))
        return {};
    colors[u"palette"_s] = palette;
    return colors;
}
