#pragma once

#include "store.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QVariantList>

#include <memory>

// Finds flakes on GitHub, GitLab and Codeberg and reads what they offer. It installs nothing: the choice goes to the list,
// with the exact version, and the rebuild does the rest.
class Flakes : public QObject {
    Q_OBJECT
    // "idle", "reading", "ready" or "failed"
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    // What Nix answered, in English, when the flake cannot be read.
    Q_PROPERTY(QString detail READ detail NOTIFY changed)
    // project, description, packages, and "config" when it only has options
    Q_PROPERTY(QVariantMap found READ found NOTIFY changed)
    // The versions that a project offers as branches, like stable and nightly. The usual one is first.
    Q_PROPERTY(QStringList channels READ channels NOTIFY channelsChanged)
    Q_PROPERTY(QString channel READ channel NOTIFY channelsChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searched)
    Q_PROPERTY(QString searchProblem READ searchProblem NOTIFY searched)
    Q_PROPERTY(QVariantList results READ results NOTIFY searched)
    // Of all the installed flakes. Each one has a state: "same", "new" or "failed".
    Q_PROPERTY(QVariantList updates READ updates NOTIFY updated)
    Q_PROPERTY(int updatesLeft READ updatesLeft NOTIFY updated)
    // The installed flakes that have new commits, and the ones whose project disappeared.
    Q_PROPERTY(QStringList newer READ newer NOTIFY watched)
    Q_PROPERTY(QStringList gone READ gone NOTIFY watched)

public:
    explicit Flakes(QObject *parent = nullptr);
    ~Flakes() override;

    QString state() const { return m_state; }
    QString problem() const { return m_problem; }
    QString detail() const { return m_detail; }
    QVariantMap found() const { return m_found; }
    QStringList channels() const { return m_channels; }
    QString channel() const { return m_reference.isEmpty() ? m_usual : m_reference; }
    // What to remember for the updates: empty for the usual branch. A chosen version or commit is
    // remembered too, so that an update never leaves it for the usual branch.
    Q_INVOKABLE QString followed() const { return m_reference != m_usual ? m_reference : QString(); }
    bool searching() const { return m_waiting > 0; }
    QString searchProblem() const { return m_searchProblem; }
    QVariantList results() const { return m_results; }
    QVariantList updates() const { return m_updates; }
    int updatesLeft() const { return m_updatesLeft; }

    // "github:owner/project" (or gitlab:, codeberg:) with an optional version, or empty when the text is not a link.
    Q_INVOKABLE static QString address(const QString &text);
    Q_INVOKABLE void read(const QString &text);
    // The options of a module, answered by settingsRead. The folder gives the versions of nixpkgs and Home Manager.
    Q_INVOKABLE void readSettings(const QString &key, const QString &folder) { askSettings(key, folder, true); }
    Q_INVOKABLE void cancelSettings();
    Q_INVOKABLE void search(const QString &text);
    Q_INVOKABLE void close();
    Q_INVOKABLE void checkUpdates(const QStringList &keys, const QVariantMap &branches);
    Q_INVOKABLE void cancelUpdates();
    // Asks git for the last commits, without any limit, then Nix whether they change the application.
    Q_INVOKABLE void watch(const QStringList &keys, const QVariantMap &branches);
    QStringList newer() const { return m_newer; }
    QStringList gone() const { return m_gone; }
    // One line for each news of the last watch, to tell them only once.
    QStringList news() const { return m_news; }

signals:
    void watched();
    // Each option has a path, a type (bool, choice, text, number or other), a description and often a default.
    void settingsRead(const QString &key, const QVariantList &options, bool worked);
    void changed();
    void searched();
    void channelsChanged();
    void updated();
    void updatesReady();

private:
    static QStringList patterns(const QString &reference);
    static QString commitOf(const QString &answer);
    void run(const QStringList &arguments, const std::function<void(const QJsonObject &)> &done);
    void askSettings(const QString &key, const QString &folder, bool defaults);
    void findFolder(const QString &flake);
    void readAll(const QString &flake);
    QString file(const QString &project, const QString &version) const;
    void readChannels(const QString &project);
    void addChannels(const QString &project, const QString &readme);
    void readVersion(const QString &flake);
    void readPackages(const QString &project, const QString &version, const QString &description);
    void readSearch(QNetworkReply *reply, bool shop);
    void finishSearch();
    void nextUpdate();
    void compare(QVariantMap update, const QString &attribute);
    static QString reading(const QString &attribute);
    struct Watch {
        QList<std::pair<QStringList, QString>> moved; // the keys of one version, and the newest commit
        QStringList newer, gone, news;
    };
    void confirm(const std::shared_ptr<Watch> &found);
    void compareAll(const QStringList &keys, const QString &latest, const std::shared_ptr<Watch> &found);
    void addUpdate(QVariantMap update, const QString &state, const QString &problem = {});
    void setState(const QString &state, const QString &problem = {}, const QString &detail = {});

    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_check;
    QPointer<QProcess> m_process;
    QPointer<QProcess> m_settings;
    QString m_folder; // where flake.nix is, empty at the top of the project
    QString m_state = QStringLiteral("idle");
    QString m_problem;
    QString m_detail;
    QVariantMap m_found;
    int m_search = 0; // the answers of an older search are ignored
    int m_waiting = 0;
    QString m_searchProblem;
    QVariantList m_results;
    QObject *m_round = nullptr; // owns what runs for the updates, deleting it stops everything
    QStringList m_queue;
    QVariantMap m_followed;
    QString m_reference; // the branch, version or commit that was asked, empty for the usual one
    QString m_usual;
    QStringList m_references;
    QStringList m_channels;
    QString m_channelsOf;
    QObject *m_channelRound = nullptr;
    int m_updatesLeft = 0;
    QVariantList m_updates;
    QObject *m_watch = nullptr; // owns the git processes of a watch
    int m_watching = 0;
    QHash<QString, bool> m_changed; // "key commit": whether this commit changes the application
    QStringList m_newer;
    QStringList m_gone;
    QStringList m_news;
};
