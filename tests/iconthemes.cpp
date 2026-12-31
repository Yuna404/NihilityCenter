#include "../src/folderpaint.h"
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

    void paint()
    {
        QTemporaryDir made;
        const auto read = [&made](const QString &path) { QFile file(made.filePath(path)); return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString(); };
        const auto link = [this](const QString &to, const QString &name) { QVERIFY(QFile::link(to, m_folder.filePath(u"Papirus/48/places/"_s + name))); };
        put(u"Papirus/index.theme"_s, "[Icon Theme]\nName=P\nInherits=breeze\nDirectories=48/places,48/actions,48/apps,../out\nScaledDirectories=48@2/places\n[48/places]\nSize=48\nContext=Places\n[48@2/places]\nSize=48\nScale=2\nContext=Places\n[48/actions]\nSize=48\nContext=Actions\n[48/apps]\nSize=48\nContext=Applications\n[../out]\nSize=48\nContext=Places\n");
        put(u"Papirus/48/places/folder-blue.svg"_s, "<a fill=\"#5294E2\"/><b fill=\"#4877b1\"/><c fill=\"#1d344f\"/><d fill=\"#123456\"/>");
        for (const auto one : { "folder-blue-documents", "user-blue-home", "folder-red", "folder-red-documents", "user-red-home" })
            put(u"Papirus/48/places/%1.svg"_s.arg(QLatin1StringView(one)), "<a fill=\"#5294e2\"/>");
        put(u"Papirus/48/places/folder-symbolic.svg"_s, "<a fill=\"#5294e2\"/>");
        put(u"Papirus/48/places/user-trash.svg"_s, "<b fill=\"#4877b1\"/>");
        put(u"Papirus/48/places/start-here.svg"_s, "<a fill=\"#5294e2\"/>");
        put(u"Papirus/48/actions/folder-new.svg"_s, "<a fill=\"#5294e2\"/>");
        put(u"Papirus/48/apps/folderer.svg"_s, "<a fill=\"#5294e2\"/>");
        link(u"folder-blue.svg"_s, u"folder.svg"_s);
        link(u"user-blue-home.svg"_s, u"user-home.svg"_s);
        link(u"folder.svg"_s, u"inode-directory.svg"_s);
        QVERIFY(QDir().mkpath(m_folder.filePath(u"Papirus/48@2"_s)) && QFile::link(u"../48/places"_s, m_folder.filePath(u"Papirus/48@2/places"_s)));

        const auto pink = FolderPaint::colors(u"#ffb0d0"_s, u"#501030"_s, true);
        QVERIFY(pink.good() && QColor(pink.back).lightness() < QColor(pink.front).lightness() && !FolderPaint::colors(u"pink"_s, u"#501030"_s, true).good());
        const QStringList folders { m_folder.path() };
        const QString name = FolderPaint::make(folders, u"Papirus"_s, pink, made.path());
        QCOMPARE(FolderPaint::base(name), u"Papirus"_s);
        QVERIFY(name != "Papirus"_L1 && FolderPaint::make(folders, u"Papirus"_s, pink, made.path()) == name);
        const QString painted = u"<a fill=\"#ffb0d0\"/><b fill=\"%1\"/><c fill=\"#501030\"/><d fill=\"#123456\"/>"_s.arg(pink.back);
        for (const auto one : { "48/places/folder.svg", "48/places/inode-directory.svg", "48@2/places/folder.svg" })
            QCOMPARE(read(name + u'/' + QLatin1StringView(one)), painted);
        // They keep their colors, but have to be there.
        QVERIFY(read(name + u"/48/places/folder-symbolic.svg"_s).contains(u"#5294e2"_s) && read(name + u"/48/actions/folder-new.svg"_s).contains(u"#5294e2"_s) && read(name + u"/48/places/user-trash.svg"_s).contains(u"#4877b1"_s));
        for (const auto one : { "48/places/folder-red.svg", "48/places/folder-blue-documents.svg", "48/places/start-here.svg", "48/apps" })
            QVERIFY(!QFileInfo::exists(made.filePath(name + u'/' + QLatin1StringView(one))));
        const auto index = FolderPaint::readIndex(made.filePath(name + u"/index.theme"_s));
        QCOMPARE(index[u"Icon Theme"_s][u"Inherits"_s], u"Papirus,hicolor"_s);
        QCOMPARE(index[u"Icon Theme"_s][u"Directories"_s], u"48/places,48/actions"_s);
        QCOMPARE(index[u"48@2/places"_s][u"Scale"_s], u"2"_s);
        QVERIFY(IconThemes::installed({ made.path() }).isEmpty() && IconThemes::family(name) == "Papirus"_L1);

        const QString other = FolderPaint::make(folders, u"Papirus"_s, FolderPaint::colors(u"#00ff00"_s, u"#000000"_s, true), made.path());
        QVERIFY(other != name && QDir().mkpath(made.filePath(u"Mine"_s)));
        FolderPaint::clean(made.path(), { other });
        QCOMPARE(QDir(made.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot), (QStringList { u"Mine"_s, other }));
        QCOMPARE(FolderPaint::make(folders, u"Blue"_s, pink, made.path()), u"Blue"_s);

        // Adwaita has one color for two places. Breeze has classes.
        QCOMPARE(FolderPaint::recolor(u"Adwaita"_s, u"#438de6 #a4caee #438de6 #438de6"_s, pink), u"%1 #ffb0d0 #501030 #501030"_s.arg(pink.back));
        QVERIFY(FolderPaint::recolor(u"Adwaita"_s, u"#438de6"_s, pink).isEmpty() && FolderPaint::recolor(u"Tela-circle"_s, u"#5294e2"_s, pink).isEmpty());
        QCOMPARE(FolderPaint::recolor(u"breeze-dark"_s, u"<path style=\"fill:currentColor\" class=\"ColorScheme-Accent\"/><path style=\"fill-opacity:0.33\"/>"_s, pink), u"<path style=\"fill:#ffb0d0\"/><path style=\"fill:%1\"/>"_s.arg(pink.back));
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
