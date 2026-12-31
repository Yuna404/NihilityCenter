#include "../src/ansitext.h"

#include <QtTest>

using namespace Qt::StringLiterals;

class AnsiTextTest : public QObject {
    Q_OBJECT

private slots:
    void readsTheColors()
    {
        QString file = u"background = #101014\nforeground = e0e0ff\ncursor-color = #ffffff\n"_s;
        for (int i = 0; i < 16; ++i)
            file += u"palette = %1=#0000%2\n"_s.arg(i).arg(i, 2, 16, u'0');
        const QVariantMap colors = AnsiText::palette(file);
        QCOMPARE(colors[u"foreground"_s].toString(), u"#e0e0ff"_s);
        QCOMPARE(colors[u"palette"_s].toStringList().last(), u"#00000f"_s);
        QVERIFY(AnsiText::palette(file.section(u'\n', 0, -3)).isEmpty());

        QCOMPARE(inside(u"\x1b[31;1merror:\x1b[0m <a> & b"_s, colors), u"<span style=\"color:#000001;font-weight:bold;\">error:</span> &lt;a&gt; &amp; b"_s);
        QCOMPARE(inside(u"error: no"_s, colors), u"<span style=\"color:#000001;\">error: no</span>"_s);
        QCOMPARE(inside(u"gcc> warning: x"_s, colors), u"<span style=\"color:#000004;\">gcc&gt; </span><span style=\"color:#000003;\">warning: x</span>"_s);
        QCOMPARE(inside(u"\x1b[38;5;9ma\x1b[38;2;1;2;3mb\x1b[2Kc"_s, colors),
            u"<span style=\"color:#000009;\">a</span><span style=\"color:#010203;\">b</span><span style=\"color:#010203;\">c</span>"_s);
        QCOMPARE(inside(u"one\ntwo"_s, colors), u"one<br/>two"_s);
    }

private:
    static QString inside(const QString &text, const QVariantMap &colors)
    {
        return AnsiText::html(text, colors).remove(u"<div style=\"white-space:pre-wrap\">"_s).remove(u"</div>"_s);
    }
};

QTEST_GUILESS_MAIN(AnsiTextTest)
#include "ansitext.moc"
