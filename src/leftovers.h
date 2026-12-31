#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QVariantList>

class AppImages;
class Store;

// What an application leaves in the home folder: settings, data, cache. No package knows it, so the folders are found by name.
// Only what the last search found can be deleted, and only what the user ticked.
class Leftovers : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool searching READ searching NOTIFY changed)
    // { key, path, shown, size, sure }: "sure" has exactly the name of the application, the others only look like it.
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    // What applications that are gone left behind. "", "scanning", "done" or "failed", then
    // { path, shown, size, why, app, date }: "gone" and "flatpak" are certain, "config", "close", "inside" and "unknown" are not.
    Q_PROPERTY(QString scan READ scan NOTIFY changed)
    Q_PROPERTY(QVariantList residues READ residues NOTIFY changed)
    Q_PROPERTY(bool erasing READ erasing NOTIFY changed)
    // Size of what the last removal deleted, negative when it deleted nothing. Then what refused to go.
    Q_PROPERTY(double freed READ freed NOTIFY changed)
    Q_PROPERTY(QStringList kept READ kept NOTIFY changed)

public:
    // The names to look for, without capitals or signs.
    struct Names {
        QString flatpak; // its folder is known, nothing has to be guessed. "*" is all of Flatpak
        QSet<QString> exact;
        QSet<QString> close;
        QSet<QString> files; // of its menu entries, "org.example.App"
        QSet<QString> others; // the applications that stay
        QStringList leaving; // its packages
        QSet<QString> claimed; // the names of the other applications of the list
        QStringList staying; // the packages that stay, read later: there are many
        QStringList kept; // folders that must never be touched
    };
    struct Found {
        QString path;
        double size = 0;
        bool sure = false;
    };

    // Where to look for the applications that are here, and for the ones that were.
    struct Places {
        QStringList systems; // the running system and the last one
        QStringList former; // the older ones
        QString user;
        QStringList here; // more names of applications that are here
        QStringList gone; // and of the ones that were
        QString flake;
    };
    struct Residue {
        QString path;
        QString why;
        QString app;
        double size = 0;
        qint64 date = 0;
    };

    Leftovers(Store *store, AppImages *images, QObject *parent = nullptr);

    bool searching() const { return m_searching; }
    QVariantList items() const { return m_items; }
    QString scan() const { return m_scan; }
    QVariantList residues() const { return m_residues; }
    bool erasing() const { return m_erasing > 0; }
    double freed() const { return m_freed; }
    QStringList kept() const { return m_kept; }

    // "nix:...", "flathub:...", "flake:...", "appimage:..." or "service:flatpak"
    Q_INVOKABLE void search(const QString &key, const QString &packageName) { searchAll({ QVariantMap { { QStringLiteral("key"), key }, { QStringLiteral("packageName"), packageName } } }); }
    // Several at once: { key, packageName }
    Q_INVOKABLE void searchAll(const QVariantList &applications);
    Q_INVOKABLE void look();
    // Deleted once the application is really gone. A change that is cancelled forgets them.
    Q_INVOKABLE void plan(const QString &key, const QStringList &paths);
    Q_INVOKABLE void erase(const QStringList &paths);
    Q_INVOKABLE void acknowledge();

    static QString simple(const QString &name);
    static QList<Found> find(const Names &names);
    // False when the applications of the system cannot be read: then nothing can be said.
    static bool scan(const Places &places, QList<Residue> &found);
    static bool allowed(const QString &path, const QStringList &kept);

signals:
    void changed();

private:
    Names names(const QString &key, const QString &packageName) const;
    QStringList known(const QStringList &paths) const;
    void remove(const QStringList &paths);

    Store *m_store;
    AppImages *m_images;
    bool m_searching = false;
    int m_turn = 0;
    int m_erasing = 0;
    double m_freed = -1;
    QStringList m_kept;
    QVariantList m_items;
    QString m_scan;
    QVariantList m_residues;
    QHash<QString, QStringList> m_plans;
};
