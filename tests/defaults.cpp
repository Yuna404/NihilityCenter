#include "../src/defaults.h"

#include <QtTest>

using namespace Qt::StringLiterals;

// In an empty home folder, with small applications.
class DefaultsTest : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        m_home = std::make_unique<QTemporaryDir>();
        qputenv("HOME", m_home->path().toUtf8());
        qputenv("XDG_CONFIG_HOME", path(u"config"_s).toUtf8());
        qputenv("XDG_CONFIG_DIRS", path(u"etc"_s).toUtf8());
        qputenv("XDG_DATA_HOME", path(u"data"_s).toUtf8());
        // The types of files stay the ones of the system.
        if (m_system.isNull())
            m_system = qEnvironmentVariable("XDG_DATA_DIRS", u"/usr/share"_s);
        qputenv("XDG_DATA_DIRS", (path(u"share"_s) + u':' + m_system).toUtf8());
        qputenv("XDG_CURRENT_DESKTOP", "umbriel");
        app(u"viewer"_s, u"image/png;image/jpeg;image/gif;image/webp;image/bmp;image/tiff;"_s);
        app(u"painter"_s, u"image/png;image/jpeg;image/gif;image/webp;image/bmp;image/tiff;image/svg+xml;"_s);
        app(u"editor"_s, u"text/plain;image/svg+xml;"_s);
        app(u"archiver"_s, u"application/zip;"_s);
    }

    void changesOneLine()
    {
        const QString text = u"# mine\n[Added Associations]\nimage/png=a.desktop;\n\n[Default Applications]\nimage/png=a.desktop;\nimage/png=b.desktop;\ntext/plain=c.desktop\n\n[Removed Associations]\n"_s;
        const QString group = u"Default Applications"_s;
        QCOMPARE(Defaults::withEntry(text, group, u"image/png"_s, { u"z.desktop"_s }),
            u"# mine\n[Added Associations]\nimage/png=a.desktop;\n\n[Default Applications]\nimage/png=z.desktop;\ntext/plain=c.desktop\n\n[Removed Associations]\n"_s);
        QCOMPARE(Defaults::withEntry(text, group, u"image/gif"_s, { u"z.desktop"_s }),
            QString(text).replace(u"c.desktop\n"_s, u"c.desktop\nimage/gif=z.desktop;\n"_s));
        QCOMPARE(Defaults::withEntry(text, u"Added Associations"_s, u"image/png"_s, {}), QString(text).replace(u"[Added Associations]\nimage/png=a.desktop;\n"_s, u"[Added Associations]\n"_s));
        QCOMPARE(Defaults::withEntry(QString(), group, u"a/b"_s, { u"z.desktop"_s }), u"[Default Applications]\na/b=z.desktop;\n"_s);
        QCOMPARE(Defaults::withEntry(u"[Default Applications]"_s, group, u"a/b"_s, { u"z.desktop"_s }), u"[Default Applications]\na/b=z.desktop;\n"_s);
    }

    void readsInOrder()
    {
        write(u"etc/mimeapps.list"_s, u"[Default Applications]\nimage/png=painter.desktop;\nimage/gif=painter.desktop\n"_s);
        write(u"config/mimeapps.list"_s, u"[Default Applications]\nimage/png=gone.desktop;viewer.desktop;\nimage/x-ms-bmp=painter.desktop;\n"_s);
        Defaults defaults;
        defaults.refresh();
        QCOMPARE(opens(defaults, u"image/png"_s), u"viewer.desktop"_s);
        QCOMPARE(opens(defaults, u"image/gif"_s), u"painter.desktop"_s);
        QCOMPARE(opens(defaults, u"image/bmp"_s), u"painter.desktop"_s); // under its other name
        write(u"config/umbriel-mimeapps.list"_s, u"[Default Applications]\nimage/png=painter.desktop;\n"_s);
        defaults.refresh();
        QCOMPARE(opens(defaults, u"image/png"_s), u"painter.desktop"_s);
        // Both files follow, or the choice would do nothing.
        defaults.choose(u"image/png"_s, u"viewer.desktop"_s);
        QCOMPARE(opens(defaults, u"image/png"_s), u"viewer.desktop"_s);
        QVERIFY(!read(u"config/umbriel-mimeapps.list"_s).contains("painter"));
        defaults.undo();
        QCOMPARE(opens(defaults, u"image/png"_s), u"painter.desktop"_s);
        QVERIFY(!defaults.canUndo());
    }

    void choosesAGroup()
    {
        Defaults defaults;
        defaults.refresh();
        QStringList ids;
        for (const QVariant &one : defaults.choices(u"images"_s))
            ids << one.toMap()[u"id"_s].toString();
        QVERIFY(ids.contains(u"viewer.desktop"_s) && ids.contains(u"painter.desktop"_s) && !ids.contains(u"editor.desktop"_s));
        defaults.choose(u"image/svg+xml"_s, u"editor.desktop"_s);
        defaults.chooseKind(u"images"_s, u"viewer.desktop"_s);
        QCOMPARE(opens(defaults, u"image/jpeg"_s), u"viewer.desktop"_s);
        QCOMPARE(opens(defaults, u"image/svg+xml"_s), u"editor.desktop"_s); // not for the viewer
        QVERIFY(!read(u"config/mimeapps.list"_s).contains("Added"));
        // A document is a zip file, but not for an archiver.
        for (const QVariant &one : defaults.choices(u"documents"_s))
            QVERIFY(one.toMap()[u"id"_s] != u"archiver.desktop"_s);
        // An editor of text opens every kind of text.
        defaults.chooseKind(u"text"_s, u"editor.desktop"_s);
        QVERIFY(read(u"config/mimeapps.list"_s).contains("application/json=editor.desktop;"));
        // An application that does not know the type is written as an addition.
        defaults.choose(u"image/png"_s, u"archiver.desktop"_s);
        QCOMPARE(read(u"config/mimeapps.list"_s).count("image/png=archiver.desktop;"), 2);
    }

    void keepsTheLink()
    {
        write(u"dotfiles/mimeapps.list"_s, u"[Default Applications]\nimage/png=painter.desktop;\n"_s);
        QDir().mkpath(path(u"config"_s));
        QVERIFY(QFile::link(path(u"dotfiles/mimeapps.list"_s), path(u"config/mimeapps.list"_s)));
        Defaults defaults;
        defaults.refresh();
        defaults.choose(u"image/png"_s, u"viewer.desktop"_s);
        QVERIFY(QFileInfo(path(u"config/mimeapps.list"_s)).isSymLink());
        QCOMPARE(read(u"dotfiles/mimeapps.list"_s), "[Default Applications]\nimage/png=viewer.desktop;\n");
        QCOMPARE(defaults.problem(), QString());
    }

    void searches()
    {
        Defaults defaults;
        defaults.refresh();
        QCOMPARE(defaults.search(u"*.MKV"_s).value(0).toMap()[u"type"_s].toString().section(u'/', 0, 0), u"video"_s);
        QVERIFY(defaults.search(u"."_s).isEmpty());
        QCOMPARE(defaults.choicesFor(u"image/png"_s).value(0).toMap()[u"fits"_s].toBool(), true);
        for (const QVariant &kind : defaults.kinds())
            QVERIFY2(!kind.toMap()[u"types"_s].toList().isEmpty(), qPrintable(kind.toMap()[u"id"_s].toString()));
    }

private:
    QString path(const QString &name) const { return m_home->filePath(name); }
    void write(const QString &name, const QString &text) const
    {
        QDir().mkpath(QFileInfo(path(name)).path());
        QFile file(path(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text.toUtf8());
    }
    QByteArray read(const QString &name) const
    {
        QFile file(path(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    void app(const QString &id, const QString &types) const { write(u"share/applications/"_s + id + u".desktop"_s, u"[Desktop Entry]\nType=Application\nName=%1\nExec=%1 %f\nMimeType=%2\n"_s.arg(id, types)); }
    static QString opens(const Defaults &defaults, const QString &type)
    {
        for (const QVariant &kind : defaults.kinds())
            for (const QVariant &one : kind.toMap()[u"types"_s].toList())
                if (one.toMap()[u"type"_s] == type)
                    return one.toMap()[u"app"_s].toMap()[u"id"_s].toString();
        return {};
    }

    std::unique_ptr<QTemporaryDir> m_home;
    QString m_system;
};

QTEST_GUILESS_MAIN(DefaultsTest)
#include "defaults.moc"
