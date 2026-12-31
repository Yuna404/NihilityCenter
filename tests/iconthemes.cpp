#include "../src/iconthemes.h"

#include <QTemporaryDir>
#include <QtTest>

using namespace Qt::StringLiterals;

class TestIconThemes : public QObject {
    Q_OBJECT
    QTemporaryDir m_folder;
    void put(const QString &name, const QByteArray &text)
    {
        const QString path = m_folder.filePath(name);
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(text) >= 0);
    }

private slots:
    void themes()
    {
        const QByteArray index = "[Icon Theme]\nName=A\nInherits=Base\nDirectories=16/places,scalable/places\n[16/places]\nSize=16\n[scalable/places]\nSize=16\nType=Scalable\nMinSize=8\nMaxSize=512\n";
        put(u"Blue-Dark/index.theme"_s, index);
        put(u"Blue-Dark/16/places/folder.png"_s, "x");
        put(u"Blue-Dark/scalable/places/folder.svg"_s, "x");
        put(u"Blue/index.theme"_s, index);
        put(u"Blue/16/places/folder.png"_s, "x");
        put(u"Blue-Dark-dms-0123abcd/index.theme"_s, index);
        put(u"Blue-Dark-dms-0123abcd/16/places/folder.png"_s, "x");
        put(u"Base/index.theme"_s, index);
        put(u"Base/16/places/user-home.png"_s, "x");
        put(u"Pointer/cursors/default"_s, "x");
        const QStringList folders { m_folder.path() };
        QCOMPARE(IconThemes::installed(folders), QStringList { u"Blue"_s });
        QCOMPARE(IconThemes::version(folders, u"Blue"_s, true), u"Blue-Dark"_s);
        QCOMPARE(IconThemes::version(folders, u"Blue"_s, false), u"Blue"_s);
        QVERIFY(IconThemes::version(folders, u"../Blue"_s, true).isEmpty() && IconThemes::version(folders, u"Red"_s, true).isEmpty());
        QCOMPARE(IconThemes::family(u"Blue-Dark-dms-0123abcd"_s), u"Blue"_s);
        QVERIFY(IconThemes::find(folders, u"Blue-Dark"_s, u"folder"_s).endsWith(u"scalable/places/folder.svg"_s));
        QVERIFY(IconThemes::find(folders, u"Blue"_s, u"user-home"_s).endsWith(u"Base/16/places/user-home.png"_s));
        QVERIFY(IconThemes::find(folders, u"Blue"_s, u"user-home"_s, false).isEmpty());
    }

    void lines()
    {
        const auto with = [](const QString &text) { return IconThemes::withLine(text, u"Settings"_s, u"gtk-icon-theme-name"_s, u"Blue"_s); };
        QCOMPARE(with({}), u"[Settings]\ngtk-icon-theme-name=Blue\n"_s);
        QCOMPARE(with(u"# mine\n[Other]\ngtk-icon-theme-name=A\n[Settings]\nx=1\ngtk-icon-theme-name = A\ny=2\n"_s), u"# mine\n[Other]\ngtk-icon-theme-name=A\n[Settings]\nx=1\ngtk-icon-theme-name=Blue\ny=2\n"_s);
        QCOMPARE(with(u"[Settings]\nx=1"_s), u"[Settings]\ngtk-icon-theme-name=Blue\nx=1"_s);
        QCOMPARE(with(u"[Other]\nx=1\n"_s), u"[Other]\nx=1\n\n[Settings]\ngtk-icon-theme-name=Blue\n"_s);
    }
};

QTEST_GUILESS_MAIN(TestIconThemes)
#include "iconthemes.moc"
