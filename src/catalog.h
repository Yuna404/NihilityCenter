#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QVariantList>

// One application. It can come from nixpkgs, from Flathub, or from both.
struct App {
    QString key; // "nix:<attribute>" or "flathub:<id>"
    QString name;
    QString summary;
    QString description;
    QString englishSummary; // only used to build the index
    QString englishDescription;
    QString developer;
    QString homepage;
    QString icon;
    QString kind; // generic icon, used without a picture
    QString attribute;
    QString packageName;
    QString nixVersion;
    QString flatpak;
    QString flatpakVersion;
    QString haystack; // the text used by the search, without capitals nor accents
    QStringList categories;
    QStringList screenshots;
    bool verified = false;
    bool featured = false;
    bool flathubFirst = false; // its authors ask for the one of Flathub
    QString parent; // the attribute of the usual edition, when this one is special: firefox for firefox-esr
    QString edition; // what is special in it, "ed-" in Tr.qml
};

// The nixpkgs that is shown: the one of the configuration, or another channel.
struct Channel {
    QJsonObject locked; // the exact version of nixpkgs, for Nix
    QJsonObject home; // the same for Home Manager, when it is there
    QString input; // its name in flake.nix, or its address
    QString name; // nixos-unstable, nixos-26.05...
    QString hash;
};

class Channels;

struct Index {
    QList<App> apps;
    QHash<QString, int> byAttribute;
    QHash<QString, int> byFlatpak;
    QHash<QString, QList<int>> editions; // the special ones, by the attribute of the usual one
};

// Finds the nixpkgs of a configuration in its flake.lock, whatever its name or channel.
Channel readChannel(const QString &flake);

// The list of every application, built in the background from nixpkgs and Flathub.
class Catalog : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool nixReady READ nixReady NOTIFY changed)
    Q_PROPERTY(bool flathubReady READ flathubReady NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString channel READ channel NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)

public:
    explicit Catalog(const QString &flake, bool flathub, const Channels *channels, QObject *parent = nullptr);

    bool nixReady() const { return m_nixReady; }
    bool flathubReady() const { return m_flathubReady; }
    QString error() const { return m_error; }
    QString channel() const { return m_channel.name; }
    int count() const { return m_count; }

    Q_INVOKABLE void load(); // also to try again what failed
    void unload();
    void translate();
    Q_INVOKABLE QVariantList search(const QString &text, int limit = 80) const;
    // For a word with a typing mistake: the applications with nearly this name.
    Q_INVOKABLE QVariantList near(const QString &text, int limit = 6) const;
    Q_INVOKABLE QVariantList category(const QString &name, int limit = 300) const;
    Q_INVOKABLE QVariantList featured() const;
    Q_INVOKABLE QVariantMap app(const QString &key) const;

    // Text output used by the tests and by "nihility-center --search".
    QString dumpMatches() const;

signals:
    void changed();

private:
    void follow();
    void loadNixpkgs();
    void loadFlathub();
    void rebuild();
    void fail(const QString &message);
    int find(const QString &key) const;
    bool usable(const App &app) const { return m_useFlathub || !app.attribute.isEmpty(); }
    static QVariantMap toMap(const App &app);

    QString m_flake;
    const Channels *m_channels;
    bool m_useFlathub; // when false, Flathub only gives the icons and the descriptions
    int m_count = 0;
    QString m_cache;
    QString m_error;
    Channel m_channel;
    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    QNetworkAccessManager m_network;
    QList<App> m_nix;
    QList<App> m_flathub;
    Index m_index;
    QString m_searched; // the version that Nix is listing now
    bool m_fetching = false; // Flathub
    bool m_loaded = false;
    bool m_translating = false;
    bool m_nixReady = false;
    bool m_flathubReady = false;
    int m_generation = 0;
};
