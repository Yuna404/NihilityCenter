#include "../src/icons.h"
#include "../src/pointers.h"

#include <QDir>
#include <QImage>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

#include <zlib.h>

using namespace Qt::StringLiterals;

class TestPointers : public QObject {
    Q_OBJECT

    static QByteArray little(quint32 value, int bytes)
    {
        QByteArray data;
        for (int i = 0; i < bytes; ++i)
            data += char(value >> (8 * i));
        return data;
    }
    // A square of one color, 32 on 32, that clicks in 3, 5.
    static QByteArray cursor(QRgb color)
    {
        QByteArray body = little(40, 4) + little(32, 4) + little(64, 4) + little(1, 2) + little(32, 2) + QByteArray(24, '\0');
        for (int i = 0; i < 32 * 32; ++i)
            body += little(color, 4);
        body += QByteArray(32 * 4, '\0');
        return little(0, 2) + little(2, 2) + little(1, 2) + QByteArray("\x20\x20\0\0", 4) + little(3, 2) + little(5, 2) + little(quint32(body.size()), 4) + little(22, 4) + body;
    }
    static QByteArray chunk(const QByteArray &name, const QByteArray &body) { return name + little(quint32(body.size()), 4) + body + QByteArray(body.size() & 1, '\0'); }
    static QByteArray animated()
    {
        const QByteArray head = little(36, 4) + little(2, 4) + little(3, 4) + QByteArray(16, '\0') + little(6, 4) + little(3, 4);
        const QByteArray frames = "fram" + chunk("icon", cursor(0xffff0000)) + chunk("icon", cursor(0xff00ff00));
        const QByteArray all = "ACON" + chunk("anih", head) + chunk("rate", little(3, 4) + little(6, 4) + little(60, 4)) + chunk("seq ", little(0, 4) + little(1, 4) + little(0, 4)) + chunk("LIST", frames);
        return chunk("RIFF", all);
    }
    static QByteArray zip(const QList<std::pair<QByteArray, QByteArray>> &files, quint32 lie = 0)
    {
        QByteArray out;
        QByteArray list;
        for (const auto &[name, data] : files) {
            QByteArray packed = qCompress(data).mid(6);
            packed.chop(4);
            const QByteArray sizes = little(quint32(packed.size()), 4) + little(lie ? lie : quint32(data.size()), 4) + little(quint32(name.size()), 2);
            const quint32 place = quint32(out.size());
            out += "PK\3\4" + little(20, 2) + little(0, 2) + little(8, 2) + QByteArray(8, '\0') + sizes + little(0, 2) + name + packed;
            list += "PK\1\2" + little(20, 2) + little(20, 2) + little(0, 2) + little(8, 2) + QByteArray(8, '\0') + sizes + QByteArray(12, '\0') + little(place, 4) + name;
        }
        return out + list + "PK\5\6" + QByteArray(4, '\0') + little(quint32(files.size()), 2) + little(quint32(files.size()), 2) + little(quint32(list.size()), 4) + little(quint32(out.size()), 4) + little(0, 2);
    }
    static void write(const QString &path, const QByteArray &data)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
    }

private slots:
    void animation()
    {
        const QByteArray data = Pointers::convert(animated());
        const auto number = [&data](qsizetype place) { return qFromLittleEndian<quint32>(data.constData() + place); };
        QCOMPARE(number(12), 15u); // three steps in five sizes
        const QList<quint32> delays { 50, 100, 1000 };
        for (int i = 0; i < 3; ++i) { // the ones of 32
            const quint32 place = number(16 + 12 * (3 + i) + 8);
            QCOMPARE(number(place + 8), 32u);
            QCOMPARE(number(place + 24), 3u);
            QCOMPARE(number(place + 28), 5u);
            QCOMPARE(number(place + 32), delays[i]);
            QCOMPARE(number(place + 36), i == 1 ? 0xff00ff00 : 0xffff0000);
        }
        for (const int side : { 24, 32, 48, 64, 96 })
            QCOMPARE(PointerImages::read(data, side).size(), QSize(side, side));
        // Cut anywhere, or nothing to see.
        const QByteArray whole = animated();
        for (qsizetype size = 0; size < whole.size(); size += 97)
            Pointers::convert(whole.left(size));
        QVERIFY(Pointers::convert(cursor(0x00000000)).isEmpty());
        QVERIFY(Pointers::convert("nothing").isEmpty());
    }
    void names()
    {
        QString name;
        auto found = Pointers::roles({ u"a/one.ani"_s, u"a/Two.ani"_s, u"a/Busy.ani"_s, u"a/install.inf"_s },
            u"[Scheme.Reg]\r\nHKCU,\"Control Panel\\Cursors\\Schemes\",\"%SCHEME_NAME%\",,\"%10%\\%CUR_DIR%\\%pointer%,%10%\\%CUR_DIR%\\%help%\"\r\n[Strings]\r\nCUR_DIR = \"Cursors\\X\"\r\nSCHEME_NAME = \"My Theme\"\r\npointer = \"two.ani\"\r\nhelp\t= \"One.ani\"\r\n"_s, &name);
        QCOMPARE(name, u"My Theme"_s);
        QCOMPARE(found, (QMap<QString, QString> { { u"arrow"_s, u"a/Two.ani"_s }, { u"help"_s, u"a/one.ani"_s }, { u"wait"_s, u"a/Busy.ani"_s } }));
        found = Pointers::roles({ u"Normal Select.cur"_s, u"Link Select.ani"_s, u"Handwriting.cur"_s, u"Diagonal Resize 1.cur"_s, u"Diagonal Resize 2.cur"_s, u"Working in Background.ani"_s, u"Alternate Select.cur"_s, u"Text Select.cur"_s }, {}, &name);
        QCOMPARE(found, (QMap<QString, QString> { { u"arrow"_s, u"Normal Select.cur"_s }, { u"hand"_s, u"Link Select.ani"_s }, { u"pen"_s, u"Handwriting.cur"_s }, { u"nwse"_s, u"Diagonal Resize 1.cur"_s }, { u"nesw"_s, u"Diagonal Resize 2.cur"_s }, { u"working"_s, u"Working in Background.ani"_s }, { u"up"_s, u"Alternate Select.cur"_s }, { u"text"_s, u"Text Select.cur"_s } }));
        found = Pointers::roles({ u"aero_arrow.cur"_s, u"aero_link.cur"_s, u"aero_ns.cur"_s, u"aero_pen.cur"_s, u"aero_up.cur"_s }, {}, &name);
        QCOMPARE(found.keys(), (QStringList { u"arrow"_s, u"hand"_s, u"ns"_s, u"pen"_s, u"up"_s }));
    }
    void install()
    {
        QTemporaryDir home;
        const QString icons = home.filePath(u".icons"_s);
        const QString file = home.filePath(u"Blue Cat.zip"_s);
        write(file, zip({ { "../../out/Normal.ani", animated() }, { "../../out/Link.cur", cursor(0xff0000ff) }, { "../../out/run.exe", "no" } }));
        QString problem;
        QCOMPARE(Pointers::install(file, icons, &problem), QStringList { u"out"_s });
        QCOMPARE(problem, QString());
        QCOMPARE(QDir(icons).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList { u"out"_s });
        QCOMPARE(QFile::symLinkTarget(icons + u"/out/cursors/left_ptr"_s), icons + u"/out/cursors/default"_s);
        QVERIFY(QFileInfo(icons + u"/out/cursors/hand2"_s).size() > 1000);
        QVERIFY(!QFileInfo::exists(icons + u"/out/cursors/wait"_s));
        QVERIFY(!QFileInfo::exists(home.filePath(u"out"_s)));
        // Again: in its place. A theme of somebody else stays.
        QCOMPARE(Pointers::install(file, icons, &problem), QStringList { u"out"_s });
        write(icons + u"/Blue-Cat/index.theme"_s, "[Icon Theme]\nName=mine\n");
        write(file, zip({ { "normal.cur", cursor(0xff0000ff) } }));
        QCOMPARE(Pointers::install(file, icons, &problem), QStringList { u"Blue-Cat-2"_s });
        // A folder, without following its links.
        write(home.filePath(u"far/normal.cur"_s), cursor(0xff0000ff));
        QDir().mkpath(home.filePath(u"near"_s));
        QFile::link(home.filePath(u"far/normal.cur"_s), home.filePath(u"near/normal.cur"_s));
        QCOMPARE(Pointers::install(home.filePath(u"near"_s), icons, &problem), QStringList());
        QCOMPARE(problem, u"none"_s);
        problem.clear();
        QCOMPARE(Pointers::install(home.filePath(u"far"_s), icons, &problem), QStringList { u"far"_s });
    }
    void refused_data()
    {
        QTest::addColumn<QByteArray>("data");
        QTest::addColumn<QString>("problem");
        const QByteArray good = zip({ { "normal.cur", cursor(0xff0000ff) } });
        QTest::newRow("not a zip") << QByteArray("Rar!") << u"archive"_s;
        QTest::newRow("cut") << good.left(good.size() - 30) << u"archive"_s;
        QTest::newRow("empty") << zip({ { "a.txt", "a" } }) << u"none"_s;
        QTest::newRow("huge") << zip({ { "normal.cur", cursor(0xff0000ff) } }, 1u << 30) << u"large"_s;
        QTest::newRow("bomb") << zip({ { "normal.cur", QByteArray(64 << 20, 'a') } }, 1000) << u"archive"_s;
    }
    void refused()
    {
        QFETCH(QByteArray, data);
        QTemporaryDir home;
        write(home.filePath(u"a.zip"_s), data);
        QString problem;
        QCOMPARE(Pointers::install(home.filePath(u"a.zip"_s), home.filePath(u"icons"_s), &problem), QStringList());
        QTEST(problem, "problem");
        QVERIFY(QDir(home.filePath(u"icons"_s)).isEmpty());
    }
    void damaged()
    {
        // The same archive with a wrong byte here and there: it never crashes.
        const QByteArray good = zip({ { "normal.ani", animated() }, { "link.cur", cursor(0xff0000ff) } });
        for (int i = 0; i < 3000; ++i) {
            QByteArray data = good;
            data[(i * 7919) % data.size()] = char(i * 31);
            QString problem;
            const Pointers::Files files = Pointers::unzip(data, &problem);
            for (const QByteArray &file : files)
                if (i % 50 == 0)
                    Pointers::convert(file);
            QByteArray raw = animated();
            raw[(i * 7919) % raw.size()] = char(i * 31);
            if (i % 50 == 0)
                Pointers::convert(raw);
        }
    }
};

QTEST_MAIN(TestPointers)
#include "pointers.moc"
