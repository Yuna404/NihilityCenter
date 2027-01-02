#pragma once

#include "changelock.h"
#include "nixlog.h"

#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QSet>
#include <QStringDecoder>
#include <QUrl>
#include <QVariantMap>

#include <functional>

// Where the configuration is, written by the NixOS module in /etc/nihility-center/config.json.
struct Setup {
    QString flake;
    QString host;
    QString file; // the list of applications, the only file that is ever written
    QStringList provided; // applications enabled by an option of the configuration
    QString flathub; // "ready", or what is missing: "no-nix-flatpak", "no-flatpak"
    bool modules = false; // the configuration loads the modules of the flakes
    bool home = false; // it has Home Manager
    QStringList caches; // addresses and keys of the binary caches that the configuration already uses
    QString services; // the file with the services that each installed flake can start
    QString icons; // the file with the picture of each installed flake
    QString sessions; // the file with the login screen and the desktops of the system: "login sddm", "desktop niri"
    QStringList missing; // the ones of data/services.json that this NixOS does not have
    QStringList options; // the packages that NixOS turns on by itself, always with its own version
    QString config; // the file all this comes from
    bool flathubReady() const { return flathub == QLatin1String("ready"); }
    bool valid() const { return !flake.isEmpty() && !host.isEmpty() && !file.isEmpty(); }
};

class Channels;

// The applications of the list, the changes waiting to be applied, and the rebuild.
class Store : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool configured READ configured CONSTANT)
    Q_PROPERTY(QString flake READ flake CONSTANT)
    Q_PROPERTY(bool modules READ modules CONSTANT)
    Q_PROPERTY(bool home READ home CONSTANT)
    Q_PROPERTY(QString flathubProblem READ flathubProblem CONSTANT)
    Q_PROPERTY(bool settingUp READ settingUp NOTIFY stateChanged)
    Q_PROPERTY(bool restoring READ restoring NOTIFY stateChanged)
    // "clean", "optimise" or "compression" while the Nix store is looked after, and what it gave back ("5.2 GiB").
    // "update" or "goback" while NihilityOS changes its version, "rebuild" for the configuration as it is,
    // "shell" while it goes from DMS to Noctalia, or back, "steam" for the size of Steam.
    Q_PROPERTY(QString task READ task NOTIFY stateChanged)
    Q_PROPERTY(QString freed READ freed NOTIFY stateChanged)
    // The one that the configuration asks for: "dms" or "noctalia". Empty when it is not NihilityOS, or without a shell.
    Q_PROPERTY(QString shell READ shell NOTIFY changed)
    // The size of Steam in vars.nix: "auto" or a number like "1.5". Empty when it is not NihilityOS, or without Steam.
    Q_PROPERTY(QString steamSize READ steamSize NOTIFY changed)
    // How far the build of a version of NihilityOS is, see NixLog::progress.
    Q_PROPERTY(QVariantMap progress READ progress NOTIFY progressChanged)
    // The version from before the last update can come back.
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)
    // "password" state: this computer has no window that asks for the password, so the store asks.
    Q_PROPERTY(bool checking READ checking NOTIFY stateChanged)
    Q_PROPERTY(bool asking READ asking NOTIFY stateChanged)
    Q_PROPERTY(bool wrongPassword READ wrongPassword NOTIFY stateChanged)
    Q_PROPERTY(QString log READ log NOTIFY logChanged)
    Q_PROPERTY(QString painted READ painted NOTIFY logChanged) // its end, with the colors for a terminal
    Q_PROPERTY(QString lastLine READ lastLine NOTIFY logChanged)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY changed)
    Q_PROPERTY(QVariantList pending READ pending NOTIFY changed)
    Q_PROPERTY(QStringList managed READ managed NOTIFY changed)
    Q_PROPERTY(QStringList flakes READ flakes NOTIFY changed)
    // The branch that a flake follows, by key. Nothing for the usual one of its project.
    Q_PROPERTY(QVariantMap branches READ branches NOTIFY changed)
    // The channels of the list that have a newer version: "stable", "unstable".
    Q_PROPERTY(QStringList oldChannels READ oldChannels NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    // The updates that the last change left out, because the system cannot be built with them.
    Q_PROPERTY(QStringList skipped READ skipped NOTIFY stateChanged)

public:
    explicit Store(const Setup &setup, const Channels *channels = nullptr, QObject *parent = nullptr);
    ~Store() override;

    bool configured() const { return m_setup.valid() && !m_settingUp; }
    bool settingUp() const { return m_settingUp; }
    // A backup of the whole configuration comes back, not only a list.
    bool restoring() const { return !m_source.isEmpty(); }
    QString task() const { return m_task; }
    QString freed() const { return m_freed; }
    // The whole system changes its version, not the list.
    bool updating() const { return m_task == QLatin1String("update") || m_task == QLatin1String("goback"); }
    // The configuration as it is, with what was edited by hand.
    bool rebuilding() const { return m_task == QLatin1String("rebuild"); }
    bool switching() const { return m_task == QLatin1String("shell"); }
    bool sizing() const { return m_task == QLatin1String("steam"); }
    QString shell() const;
    QString steamSize() const;
    // For a copy of the configuration: the other applications wait meanwhile. False when one of them is changing it.
    bool hold();
    void letGo();
    bool occupied(); // by one of them
    QVariantMap progress() const { return m_progress; }
    QString flake() const { return m_setup.flake; }
    QString host() const { return m_setup.host; }
    bool modules() const { return m_setup.modules; }
    bool home() const { return m_setup.home; }
    QString flathubProblem() const;
    QString state() const { return m_state; }
    QString problem() const { return m_problem; }
    bool checking() const { return m_checking; }
    // The password window of the desktop is open, or went away without an answer: nothing has started.
    bool asking() const { return m_asking; }
    bool wrongPassword() const { return m_wrongPassword; }
    // A rebuild is not finished yet.
    bool busy() const;
    // Too late to stop: the new system is being installed.
    bool installing() const { return m_checking || m_state == QLatin1String("activating"); }
    QString log() const { return m_log; }
    QString painted() const { return m_painted; }
    QString lastLine() const { return m_lastLine; }
    int pendingCount() const { return m_add.size() + m_remove.size() + changedSettings().size() + movedKeys().size() + m_refresh.size(); }
    QVariantList pending() const;
    QStringList managed() const;
    // The same for the ones that come from a flake, which the catalogue does not know.
    QStringList flakes() const;
    // Only real names reach the list: no quote, no space, nothing that Nix could run.
    static bool validKey(const QString &key);
    int revision() const { return m_revision; }
    QStringList skipped() const { return m_skipped; }
    QVariantMap branches() const;
    QStringList oldChannels() const;
    // The names that going back to the list of a backup would add, change or remove.
    QVariantMap compare(const QString &backup) const;
    void restoreBackup(const QString &backup, const QString &backups);
    static QString backupHelper();

    // A list for another computer or another person. The settings can hold private things: only when asked.
    Q_INVOKABLE bool exportList(const QUrl &file, bool settings) const;
    // What a list would add here, one entry for each thing to accept. Nothing is changed.
    Q_INVOKABLE QVariantMap readShared(const QUrl &file) const;
    // The accepted entries join the changes that wait.
    Q_INVOKABLE void addShared(const QVariantList &entries);

    // "installed", "adding", "removing", "system" (written elsewhere in the configuration) or "".
    Q_INVOKABLE QString status(const QString &key, const QString &packageName) const;
    // A package of the configuration can move to the list when it is the plain one of nixpkgs:
    // one with its own settings or a NixOS option would lose them.
    Q_INVOKABLE bool canTakeOver(const QString &key, const QString &path) const;
    Q_INVOKABLE void toggle(const QString &key) { toggleAll({ key }); }
    Q_INVOKABLE void toggleAll(const QStringList &keys); // the window is drawn again only once
    Q_INVOKABLE void clearPending();
    // The channel of an application: "stable", "unstable", or "" for the nixpkgs of the configuration. A waiting change counts.
    Q_INVOKABLE QString channel(const QString &key) const;
    // Its full name, for the version that is installed: nixos-26.11.
    Q_INVOKABLE QString channelName(const QString &key) const;
    // NixOS has an option for it: it always follows the system.
    Q_INVOKABLE bool followsSystem(const QString &key) const { return m_setup.options.contains(key.section(u':', 1)); }
    Q_INVOKABLE bool moving(const QString &key) const { return movedKeys().contains(key); }
    // These applications come from this channel, "stable" or "unstable". The ones that already do stay as they are.
    Q_INVOKABLE void useChannel(const QStringList &keys, const QString &channel);
    Q_INVOKABLE void updateChannels();
    // Binary caches of a flake: addresses and keys. Only used when the user agreed, and as long as the flake is there.
    Q_INVOKABLE QStringList newCaches(const QString &project, const QStringList &caches) const;
    Q_INVOKABLE void useBranch(const QString &key, const QString &branch);
    // The settings of a flake, only the ones that were changed: { path: [...], value }.
    Q_INVOKABLE QVariantList settings(const QString &key) const;
    // What an installed flake can start with the session: name and text.
    Q_INVOKABLE QVariantList services(const QString &key) const;
    // The picture of an installed flake: { icon: address or "", terminal: it has no window, name, homepage }.
    Q_INVOKABLE QVariantMap picture(const QString &key) const;
    Q_INVOKABLE void useSettings(const QString &key, const QVariantList &settings);
    Q_INVOKABLE void useCaches(const QString &project, const QStringList &caches);
    Q_INVOKABLE void apply();
    // Builds and starts the configuration as it is. Nothing is updated and no file is written.
    Q_INVOKABLE void rebuild();
    // The newest NihilityOS. Only flake.lock changes: the choices and the applications of the user stay.
    Q_INVOKABLE void updateSystem();
    // The other shell of NihilityOS, with its login screen. The settings of the old one stay in the configuration.
    Q_INVOKABLE void changeShell(const QString &shell);
    // Steam reads it when it starts, so the system is built again.
    Q_INVOKABLE void changeSteamSize(const QString &size);
    // To a generation that is still there. With its own flake.lock and list, the configuration follows it.
    Q_INVOKABLE void goBack(int generation);
    // Deletes these versions of the system, then what nothing uses anymore in the Nix store. Without a number, only the second part.
    Q_INVOKABLE void clean(const QStringList &generations);
    // From now on, only this many versions of the system stay, 0 for all. These go away now.
    Q_INVOKABLE void keep(int limit, const QStringList &generations);
    Q_INVOKABLE void optimise();
    // Reads what the compression of the disk spares. Only root can.
    Q_INVOKABLE void readCompression();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void submitPassword(const QString &password);
    Q_INVOKABLE void acknowledge();
    // Asks a channel about packages, before they are added or moved. "examined" always answers.
    // Its nixpkgs, ready for Nix.
    Q_INVOKABLE QString address(const QString &channel) const;
    Q_INVOKABLE void examine(const QStringList &keys, const QString &channel);
    Q_INVOKABLE void reload();
    void recover();

    // What the system has under these names, and the names of all it has. A path of the Nix store gives its name.
    QStringList packages(const QStringList &names) const;
    // An application that is installed and has a window.
    Q_INVOKABLE bool canOpen(const QString &key, const QString &packageName) const { return !line(key, packageName).isEmpty(); }
    Q_INVOKABLE bool open(const QString &key, const QString &packageName) const;
    QStringList packages() const { return m_systemPaths.values(); }
    QSet<QString> systemPackages() const { return m_systemPackages; }
    // The applications of the last lists, some of them are gone.
    QSet<QString> formerKeys() const;
    static QString packageName(const QString &path);

    // The other parts of the list, which the rebuild does not read.
    QJsonArray extra(const QString &part) const;
    bool setExtra(const QString &part, const QJsonArray &content);

    // The first start: writes the new files of a configuration, builds it and switches to it.
    void install(const Setup &setup, const QList<std::pair<QString, QByteArray>> &files);
    // Where a copy of the files is kept before that.
    static QString copiesFolder();

signals:
    // Another application of the family changed the list or the system.
    void elsewhere();
    void changed();
    void stateChanged();
    void logChanged();
    void progressChanged();
    // These applications just left the system. An update is not in it.
    void removed(const QStringList &keys);
    // By key: version, homepage, path, unfree, and what can go wrong: missing, broken, insecure, unsupported. Empty when Nix failed.
    void examined(const QStringList &keys, const QString &channel, const QVariantMap &details);

private:
    bool readList(QSet<QString> &keys) const;
    QString listIn(const QString &folder) const;
    QVariantMap difference(const QJsonObject &list, const QSet<QString> &current) const;
    QJsonObject savedSettings() const;
    QStringList savedCaches(const QString &project) const;
    QStringList changedSettings() const;
    QJsonObject savedChannels() const;
    QString savedChannel(const QString &key) const;
    QStringList movedKeys() const;
    QJsonObject wantedChannels(const QSet<QString> &keys) const;
    bool writeList(const QSet<QString> &keys);
    bool saveFiles(const QStringList &paths);
    void restoreFiles();
    void declare(const QString &path) const;
    void saveHistory(const QByteArray &content) const;
    void readSystem();
    QStringList line(const QString &key, const QString &packageName) const;
    void readProfiles(const QStringList &profiles, const QSet<QString> &known);
    void startGroup(const QString &program, const QStringList &arguments, const std::function<void(bool, const QString &)> &done);
    void build();
    void built(const QString &system); // empty when the build failed
    bool startTrials();
    void nextTrial();
    QList<std::pair<QString, QString>> pendingUpdates() const; // old and new key
    QString lostWith(const QString &system) const;
    void activate(const QString &system);
    void look(const QString &task, const QStringList &arguments);
    void looked(int code);
    QString lockFile() const { return m_setup.flake + QLatin1String("/flake.lock"); }
    QString choicesFile() const { return m_setup.flake + QLatin1String("/vars.nix"); }
    bool startUpdate(const QString &task);
    void updateKernel();
    void setProgress(const QVariantMap &progress);
    void runAsRoot(const QStringList &command);
    void askPassword();
    QProcess *startHelper(const QString &program, const QStringList &arguments, const std::function<void(int)> &done);
    void finishActivation(int code);
    void appendLog(const QByteArray &data);
    void finish(const QString &state, const QString &problem = {});
    void setState(const QString &state, const QString &problem = {});

    bool begin();
    // False when an installation still runs without its application: nothing is certain yet.
    bool repair();
    void mend();
    bool note(const QString &system = {}, bool written = true);
    void announce() const;

    Setup m_setup;
    const Channels *m_channels;
    ChangeLock m_lock;
    ChangeLock m_copyLock;
    QFileSystemWatcher m_watcher;
    QSet<QString> m_installed;
    QSet<QString> m_add;
    QSet<QString> m_remove;
    QHash<QString, QString> m_branches; // waiting to be applied
    QHash<QString, QString> m_sources; // the channel of what is added or moved, waiting to be applied
    QSet<QString> m_refresh; // the channels to update, waiting to be applied
    QHash<QString, QJsonArray> m_settings; // waiting to be applied
    QHash<QString, QStringList> m_caches; // waiting to be applied, empty when refused
    QSet<QString> m_systemPackages;
    QSet<QString> m_systemPaths;
    QSet<QString> m_systemFlatpaks;
    QString m_state = QStringLiteral("idle");
    QString m_problem;
    QString m_log;
    QString m_painted;
    QStringDecoder m_letters { QStringDecoder::Utf8 };
    QString m_lastLine;
    // The files as they were before the change, put back when it fails.
    struct Saved {
        QString path;
        bool existed = false;
        QByteArray content;
    };
    QList<Saved> m_saved;
    bool m_settingUp = false;
    QString m_source; // the copy of a backup that is built instead of the configuration, empty otherwise
    QString m_backups; // where the configuration is saved before that backup replaces it
    // The updates tried one by one after a failure.
    bool m_trial = false;
    QList<std::pair<QString, QString>> m_queue;
    std::pair<QString, QString> m_current; // empty while the other changes are tried alone
    QSet<QString> m_tried;
    QSet<QString> m_good;
    QString m_goodSystem;
    QStringList m_skipped;
    int m_revision = 0;
    QProcess *m_process = nullptr;
    QStringList m_command; // what runs as root
    QString m_task;
    QString m_freed;
    NixLog m_nix;
    bool m_newestKernel = false; // the update already took the newest one
    QVariantMap m_progress;
    QByteArray m_answer; // what pkexec or sudo said
    bool m_checking = false;
    bool m_asking = false;
    bool m_wrongPassword = false;
};
