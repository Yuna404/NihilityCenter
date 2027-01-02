#pragma once

#include <QRegularExpression>
#include <QString>
#include <QStringList>

// A text from the web to show in the window: without its pictures, its tags and its links, that could ask another server.
// Its titles are smaller.
inline QString plainMarkdown(QString text)
{
    using namespace Qt::StringLiterals;
    static const QRegularExpression extra(u"!\\[[^\\]]*\\](\\([^)]*\\)|\\[[^\\]]*\\])|<!--.*?-->|</?[A-Za-z][^>]*>"_s, QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression link(u"\\[([^\\]]*)\\]\\([^)]*\\)"_s);
    text.replace("\r\n"_L1, "\n"_L1);
    // Again and again: two halves of a tag can make a new one.
    for (QString before; before != text;) {
        before = text;
        text.remove(extra).replace(link, u"\\1"_s).replace("!["_L1, "["_L1);
    }
    QStringList lines = text.split(u'\n');
    bool code = false;
    for (QString &line : lines) {
        if (line.trimmed().startsWith("```"_L1))
            code = !code;
        else if (!code && line.startsWith(u'#'))
            line = u"#### "_s + line.mid(line.indexOf(u' ') + 1);
    }
    return lines.join(u'\n').trimmed();
}
