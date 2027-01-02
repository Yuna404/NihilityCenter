#pragma once

#include "store.h"

#include <QObject>
#include <QVariantList>

#include <functional>

// The copies of the whole configuration, made by nix/backup.sh.
class Backups : public QObject {
    Q_OBJECT
    // path, name, date, pinned, center (whether Nihility Center is part of it), newest first
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(bool saving READ saving NOTIFY changed)
    // Where the new ones go, whether the user chose it, and whether it can be written now.
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(bool custom READ custom NOTIFY changed)
    Q_PROPERTY(bool reachable READ reachable NOTIFY changed)
    // What "inspect" found: path, ready, failed, files (kind and name), adds, changes, removes, settings.
    Q_PROPERTY(QVariantMap details READ details NOTIFY inspected)

public:
    explicit Backups(Store *store, QObject *parent = nullptr);

    QVariantList items() const { return m_items; }
    bool saving() const { return m_saving; }
    Q_INVOKABLE bool full() const; // no room left where the backups go
    QVariantMap details() const { return m_details; }

    QString folder() const;
    bool custom() const;
    bool reachable() const;

    Q_INVOKABLE void reload();
    // The next backups go there, the ones of before stay where they are. Empty: back to the folder of the application.
    // Gives the text of the problem, or nothing.
    Q_INVOKABLE QString use(const QString &url);
    // Short, for the eyes only.
    Q_INVOKABLE QString shown(const QString &path) const;
    Q_INVOKABLE void save(const QString &name, bool pin);
    Q_INVOKABLE void pin(const QString &path, bool on);
    // Opens the folder that holds it in the file manager.
    Q_INVOKABLE void show(const QString &path);
    // Refused while it is pinned.
    Q_INVOKABLE bool remove(const QString &path);
    // Compares a backup with the configuration of now. Nothing is changed.
    Q_INVOKABLE void inspect(const QString &path);
    // Built from the backup first, then the configuration becomes identical to it.
    Q_INVOKABLE void restore(const QString &path);

signals:
    void changed();
    void inspected();
    void saved(const QString &path); // empty when it failed

private:
    QStringList folders() const;
    bool known(const QString &path) const;
    void run(const QStringList &arguments, const std::function<void(bool, const QString &)> &done);

    Store *m_store;
    QVariantList m_items;
    QVariantMap m_details;
    bool m_saving = false;
    int m_turn = 0;
};
