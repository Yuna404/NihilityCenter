#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QVariantMap>

#include <functional>

// What needs more than a package: Tailscale, virtual machines, printers... The catalogue is data/services.json,
// nix/services.nix says what each one turns on. The list and the rebuild stay in Store, with "service:<id>" keys.
class Services : public QObject {
    Q_OBJECT
    // id, key, group, icon, boxes (name, on), link, runs (it has a part that can be started and stopped)
    Q_PROPERTY(QVariantList items READ items CONSTANT)
    // By id: active, openable, session (the user has to log in again), connected (Tailscale only)
    Q_PROPERTY(QVariantMap states READ states NOTIFY changed)
    // The login screen of the running system, "" without one.
    Q_PROPERTY(QString login READ login NOTIFY changed)
    // Its desktops that are not in the catalogue: they come from the configuration or from a flake.
    Q_PROPERTY(QStringList others READ others NOTIFY changed)
    // The desktop where the user is now, by id.
    Q_PROPERTY(QString desktop READ desktop CONSTANT)
    // The one that starts or stops, or waits for Tailscale
    Q_PROPERTY(QString working READ working NOTIFY changed)
    // Its page to connect, once Tailscale gave it
    Q_PROPERTY(QString address READ address NOTIFY changed)
    Q_PROPERTY(QString failed READ failed NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    explicit Services(const QStringList &missing, const QString &sessions, QObject *parent = nullptr);
    ~Services() override { stop(); }

    QVariantList items() const { return m_items; }
    QVariantMap states() const { return m_states; }
    QString working() const { return m_working; }
    QString address() const { return m_address; }
    QString failed() const { return m_failed; }
    QString problem() const { return m_problem; }

    QString login() const { return m_login; }
    QStringList others() const { return m_others; }
    QString desktop() const;

    static bool known(const QString &id);
    static bool login(const QString &id);
    // The service behind a package of nixpkgs, empty when the package is enough.
    Q_INVOKABLE QString behind(const QString &attribute) const;
    Q_INVOKABLE void refresh();
    // Until the next start of the computer. The "autostart" box is what stays.
    Q_INVOKABLE void run(const QString &id, bool on);
    Q_INVOKABLE void open(const QString &id);
    Q_INVOKABLE void connectTailscale();
    Q_INVOKABLE void cancel();

signals:
    void changed();

private:
    QVariantMap find(const QString &id) const;
    void readSessions();
    void ask(bool user);
    void askTailscale();
    void set(const QString &id, const QString &name, const QVariant &value);
    void start(const QString &program, const QStringList &arguments, const std::function<void(int, const QString &)> &done);
    void finish(const QString &problem);
    void stop();
    void login(bool allowed);

    QVariantList m_items;
    QVariantMap m_states;
    QString m_sessions;
    QString m_login;
    QStringList m_others;
    QString m_working;
    QString m_address;
    QString m_failed;
    QString m_problem;
    QPointer<QProcess> m_process;
};
