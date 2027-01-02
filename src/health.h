#pragma once

#include <QDBusArgument>
#include <QObject>
#include <QVariantList>

// What could go wrong on this computer, for the Overview. Everything is read without a password, and nothing is changed.
// A check: id, state ("good", "note" or "bad"), and what its text needs: name, unit, user, value.
class Health : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QVariantList checks READ checks NOTIFY changed)

public:
    explicit Health(QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    QVariantList checks() const { return m_checks; }

    Q_INVOKABLE void look();
    // A service that stopped. The system asks for the password when it is one of its own.
    Q_INVOKABLE void startAgain(const QString &unit, bool user);

    // ---- The Reading ---- //
    static QVariantMap space(const QString &name, qint64 free, qint64 size);
    // ManagedObjects of UDisks2.
    using Interfaces = QMap<QString, QVariantMap>;
    static QVariantList disks(const QMap<QDBusObjectPath, Interfaces> &objects);
    static QVariantList damage(const QString &folder); // /sys/fs/btrfs
    static QVariantList services(const QByteArray &json, bool user); // systemctl --failed --output=json
    static QVariantList crashes(const QByteArray &json, uint user); // coredumpctl list --json=short
    static QVariantList battery(const QString &folder); // /sys/class/power_supply

signals:
    void changed();

private:
    bool m_busy = false;
    QVariantList m_checks;
};
