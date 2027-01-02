#pragma once

#include "templatefile.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QVariant>

#include <algorithm>
#include <functional>
#include <optional>

// The applications that can follow the colors of the wallpaper. The list comes from the projects of data/templates.json.
// A template that is on has its own folder and its own file beside the ones of the person, that are never changed:
// for DankMaterialShell in ~/.config/matugen (nihility/ and dms/configs/), for Noctalia in ~/.config/noctalia.
class Templates : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString shell READ shell CONSTANT) // "dms", "noctalia" or nothing
    Q_PROPERTY(QString state READ state NOTIFY changed) // "", "loading", "ready" or "offline"
    // "key", "name", "icon", "category", "on", "here", "status", "scripts", "stale", "missing", "native", "names", "site"
    Q_PROPERTY(QVariantList apps READ apps NOTIFY changed)
    Q_PROPERTY(QString busy READ busy NOTIFY changed) // the key of the one that changes
    // "", "locked", "refused", "write", "undo" or "closed"
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(bool waits READ waits NOTIFY changed) // the colors only come with the next wallpaper
    // This shell has some of these templates itself: they are turned on in its own settings, so both always say the same.
    Q_PROPERTY(bool native READ native CONSTANT)

    struct Source {
        QString id;
        QString project;
        QString commit;
        bool native = false;
        QHash<QString, QString> looks = {}; // where the picture of an application is: a name of icon, a site, or the picture itself
        QString folder() const;
        bool ready() const;
    };

public:
    explicit Templates(QObject *parent = nullptr);

    QString shell() const { return m_shell; }
    QString state() const { return m_state; }
    QVariantList apps() const { return m_apps; }
    QString busy() const { return m_busy; }
    QString problem() const { return m_problem; }
    bool waits() const { return m_waits; }
    bool native() const { return std::ranges::any_of(m_sources, &Source::native); }

    Q_INVOKABLE void load(); // when the page opens
    Q_INVOKABLE void turnOn(const QString &key);
    Q_INVOKABLE void turnOff(const QString &key);
    // The commands and the scripts of a template, as they will run.
    Q_INVOKABLE QString scripts(const QString &key) const;
    // The explanations of its author, without the pictures.
    Q_INVOKABLE QString help(const QString &key) const;
    Q_INVOKABLE QString page(const QString &key) const;
    Q_INVOKABLE void openShellSettings() const;
    Q_INVOKABLE void openWallpapers() const; // where the shell shows them

    // Without the threads, for the checks. They give the problem.
    struct Place {
        QString shell;
        QString folder; // of the shell
        QString target(const QString &key) const { return folder + QStringLiteral("/nihility/") + key; }
        QString file(const QString &key) const;
    };
    static Place place(const QString &shell);
    static QString put(const Place &place, const QString &key, const TemplateFile::App &app);
    static QString remove(const Place &place, const QString &key);
    // The community templates that are on in Noctalia, asked to the shell itself. Nothing when it does not answer.
    static std::optional<QStringList> chosen();
    static QString choose(const QString &id, bool on);

signals:
    void changed();

private:
    struct Known {
        QHash<QString, TemplateFile::App> apps;
        QVariantList list;
        bool closed = false; // the shell did not answer
    };

    static QString running();
    bool isNative(const QString &key) const;
    static Known look(const QList<Source> &sources, const Place &place);
    void fetch();
    void unpack(const Source &source, const QByteArray &archive);
    void read();
    void change(const QString &key, const std::function<QString()> &job);
    void refreshColors();

    QString m_shell;
    Place m_place;
    QList<Source> m_sources;
    QList<Source> m_missing;
    bool m_offline = false;
    QString m_state;
    QString m_busy;
    QString m_problem;
    bool m_waits = false;
    QVariantList m_apps;
    QHash<QString, TemplateFile::App> m_known;
    QNetworkAccessManager m_network;
    QTimer m_settle;
};
