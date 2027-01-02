#include "../src/theme.h"

#include <QColor>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestTheme : public QObject {
    Q_OBJECT

    static void write(const QString &path, const QByteArray &text)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(text).replace('\'', '"'));
    }

private slots:
    void colors()
    {
        QTemporaryDir home;
        qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
        Theme theme;
        const auto color = [&theme](const char *name) { return QColor(theme.property("colors").toMap()[QString::fromLatin1(name)].toString()); };
        // Nothing from matugen yet: our colors, all of them.
        QCOMPARE(theme.choice(), u"dark"_s);
        QCOMPARE(theme.property("colors").toMap().size(), 19);
        QCOMPARE(color("text"), QColor(u"#eef0ff"_s));

        QSignalSpy changed(&theme, &Theme::changed);
        const QString path = home.filePath(u"nihility-center/theme.json"_s);
        write(path, "{'mode':'light','light':{'accent':'#006874','onAccent':'#ffffff','text':'#171d1e','accentHover':'#82d3e0','window':'wrong'}}");
        QTRY_COMPARE(theme.choice(), u"matugen"_s);
        QCOMPARE(color("accent"), QColor(u"#006874"_s));
        QCOMPARE(color("window"), QColor(u"#f0ebfc"_s));
        // The pale color of matugen would hide the white words.
        QVERIFY(color("accentHover").lightnessF() < color("accent").lightnessF());

        for (const char *broken : { "", "{", "[]", "{'light':3,'mode':7}" }) {
            write(path, broken);
            QTRY_COMPARE(theme.choice(), u"dark"_s);
            QCOMPARE(color("text"), QColor(u"#eef0ff"_s));
            write(path, "{'mode':'dark','dark':{'accent':'#123456'}}");
            QTRY_COMPARE(theme.choice(), u"matugen"_s);
        }
    }
};

QTEST_MAIN(TestTheme)
#include "theme.moc"
