#pragma once

#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QStringList>
#include <QVariant>

#include <functional>

// The theme of the icons, so of the folders, for every application: GTK, Qt, the file managers.
// DMS writes it everywhere by itself, so it is asked to. Without DMS, the files are written from here.
class IconThemes : public QObject {
    Q_OBJECT
    // "id", "installed", and "package" for the ones that can be added. A theme with a dark and a light version is one entry.
    Q_PROPERTY(QVariantList themes READ themes NOTIFY changed)
    Q_PROPERTY(QString current READ current NOTIFY changed)
    // The folders in the colors of the wallpaper: DMS paints them, and with Noctalia it is done from here (folderpaint.h).
    Q_PROPERTY(bool canPaint READ canPaint CONSTANT)
    Q_PROPERTY(bool painted READ painted NOTIFY changed)
    // This theme keeps its own colors.
    Q_PROPERTY(bool plain READ plain NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // "locked" when a file belongs to the configuration, "shell" when DMS does not answer, "colors" when Noctalia does not.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    // Chosen, and used as soon as it is installed.
    Q_PROPERTY(QString wish READ wish NOTIFY changed)

public:
    // The one that runs: "dms", "noctalia" or nothing.
    explicit IconThemes(const QString &shell, QObject *parent = nullptr);

    QVariantList themes() const { return m_themes; }
    QString current() const { return m_current; }
    bool canPaint() const { return m_shell == QLatin1StringView("dms") || m_shell == QLatin1StringView("noctalia"); }
    bool painted() const { return m_painted; }
    bool plain() const { return m_plain; }
    bool busy() const { return m_busy; }
    QString problem() const { return m_problem; }
    QString wish() const { return m_wish; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void choose(const QString &id, bool dark);
    Q_INVOKABLE void paint(bool on, bool dark);
    Q_INVOKABLE void wishFor(const QString &id, bool dark);
    // After an installation.
    void grant();

    // ---- Files ---- //

    static QStringList folders(); // where the themes are, the ones of the person first
    static QString family(const QString &theme); // without "-Dark", nor the mark of the painted ones
    // The version of a family for a dark or a light session, or nothing when it is not installed.
    static QString version(const QStringList &folders, const QString &family, bool dark);
    static QStringList installed(const QStringList &folders); // the families
    // The file of an icon, in this theme only or in the ones it is made from too.
    static QString find(const QStringList &folders, const QString &theme, const QString &icon, bool parents = true);
    // One line of a settings file, the rest of the text stays as it is.
    static QString withLine(const QString &text, const QString &section, const QString &key, const QString &value);
    static QString inUse();
    // Names of DMS that are not a theme of the disk.
    static bool ofDms(const QString &id) { return id == QLatin1StringView("dux-icons") || id == QLatin1StringView("System Default"); }
    // Puts a theme everywhere. Takes a moment. Gives the problem, "missing" when it is not installed.
    static QString use(const QString &shell, const QString &id, bool dark);
    static bool painted(const QString &shell);
    static QString setPainted(const QString &shell, bool on);
    // After a change of color: "nihility-center --paint-folders".
    static QString follow();

signals:
    void changed();

private:
    static QString place(const QString &shell, const QString &theme);
    static QString dress(bool paint, const QString &theme);
    static QString write(const QString &theme);
    static QString ask(const QString &key, const QString &value);
    void run(const std::function<QString()> &work, const std::function<void()> &done);

    const QString m_shell;
    QVariantList m_themes;
    QString m_current;
    QString m_problem;
    QString m_wish;
    bool m_dark = true;
    bool m_painted = false;
    bool m_plain = false;
    bool m_busy = false;
};

// What a theme looks like: image://folders/<family>/<icon>. The ones that are not installed have their pictures in data/folders.
class FolderImages : public QQuickImageProvider {
public:
    FolderImages()
        : QQuickImageProvider(Image)
    {
    }
    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override;
};
