#pragma once

#include "store.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QVariantMap>

// The first start: finds the NixOS configuration, prepares the lines to add, and shows them.
// Nothing is written before install(), which gives the work to the Store.
class Wizard : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool needed READ needed CONSTANT)
    Q_PROPERTY(QVariantList folders READ folders NOTIFY changed)
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(QStringList hosts READ hosts NOTIFY changed)
    Q_PROPERTY(QString host READ host NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QVariantList preview READ preview NOTIFY changed)
    Q_PROPERTY(QString manualInput READ manualInput NOTIFY changed)
    Q_PROPERTY(QString manualModules READ manualModules NOTIFY changed)
    Q_PROPERTY(QString moveCommands READ moveCommands NOTIFY changed)
    Q_PROPERTY(QString user READ user CONSTANT)

public:
    Wizard(Store *store, bool needed, QObject *parent = nullptr);

    bool needed() const { return m_needed; }
    QVariantList folders() const { return m_folders; }
    QString folder() const { return m_folder; }
    QStringList hosts() const { return m_hosts; }
    QString host() const { return m_host; }
    bool busy() const { return m_busy; }
    // "", "no-config", "no-flake", "read-only", "unreadable", "no-host", "manual", "no-address", "root"
    QString problem() const { return m_problem; }
    QString message() const { return m_message; }
    QVariantList preview() const;
    QString manualInput() const;
    QString manualModules() const;
    QString moveCommands() const;
    QString user() const { return m_user; }

    Q_INVOKABLE void scan();
    Q_INVOKABLE void choose(const QString &folder);
    Q_INVOKABLE void chooseHost(const QString &host);
    Q_INVOKABLE void install();
    Q_INVOKABLE void copy(const QString &text) const;

    // The new files, for the screen and for "nihility-center --setup".
    struct Change {
        QString name;
        bool created = false;
        QByteArray before;
        QByteArray after;
    };
    static QVariantList difference(const QString &before, const QString &after);
    static QString moduleFile(const QString &user, const QString &folder, const QString &host);
    static QString address();

signals:
    void changed();

private:
    void readHosts();
    void prepare();
    void stop(const QString &problem, const QString &message = {});

    Store *m_store;
    bool m_needed;
    QString m_user;
    QVariantList m_folders;
    QString m_folder;
    QStringList m_hosts;
    QString m_host;
    QString m_nixpkgs;
    QString m_problem;
    QString m_message;
    bool m_busy = false;
    int m_question = 0;
    QList<Change> m_changes;
};
