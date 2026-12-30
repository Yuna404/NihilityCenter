#pragma once

#include <QObject>
#include <QVariantList>

#include <functional>

// What a Flatpak application can reach. The choices are the ones of "flatpak override --user", for this account.
class Permissions : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString id READ id NOTIFY changed)
    // kind ("files", "devices" or "sound"), name, on
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)

public:
    using QObject::QObject;

    QString id() const { return m_id; }
    QVariantList items() const { return m_items; }
    bool failed() const { return m_failed; }

    // Empty when the application is not installed.
    Q_INVOKABLE void read(const QString &id);
    Q_INVOKABLE void set(const QString &kind, const QString &name, bool on);

    // The lists of the author, then the ones after the choices of the user.
    static QVariantList list(const QString &original, const QString &current);

signals:
    void changed();

private:
    void run(const QStringList &arguments, const std::function<void(int, const QString &)> &done);

    QString m_id;
    QVariantList m_items;
    bool m_failed = false;
    int m_turn = 0; // only the last question counts
};
