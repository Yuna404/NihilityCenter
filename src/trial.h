#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>

// Opens a package of nixpkgs without installing it. Nix downloads it in its store, where the next cleanup removes it.
class Trial : public QObject {
    Q_OBJECT
    // "idle", "getting", "opened", "terminal" (no window, only commands) or "failed"
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString attribute READ attribute NOTIFY changed)

public:
    using QObject::QObject;
    ~Trial() override { stop(); }

    QString state() const { return m_state; }
    QString attribute() const { return m_attribute; }
    bool busy() const { return m_process; }

    Q_INVOKABLE void start(const QString &flake, const QString &nixpkgsInput, const QString &attribute);
    Q_INVOKABLE void cancel();

    // The command of the main application of a package, empty when it has no window.
    static QStringList command(const QStringList &packages);
    // What a .desktop file starts, looked for in this folder first.
    static QStringList line(const QString &file, const QString &programs = {});
    // On its own: closing Nihility Center does not close it.
    static bool launch(QStringList line);

signals:
    void changed();

private:
    void stop();
    void setState(const QString &state);

    QString m_state = QStringLiteral("idle");
    QString m_attribute;
    QPointer<QProcess> m_process;
};
