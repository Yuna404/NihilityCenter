#pragma once

#include <QJsonObject>
#include <QObject>
#include <QVariantList>

class QProcess;

// The updates of NihilityOS. A configuration made of it has an input named nihilityos: without one, all this stays hidden.
class Updates : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    // "idle", "checking", "ready" or "failed"
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(bool fresh READ fresh NOTIFY changed)
    // When the version of this computer was made, and the newest one. Seconds, 0 when unknown.
    Q_PROPERTY(qint64 installed READ installed NOTIFY changed)
    Q_PROPERTY(qint64 newest READ newest NOTIFY changed)
    // The parts of CHANGELOG.md: { title, lines: [{ text, point }], fresh }. The fresh ones are not on this computer yet.
    Q_PROPERTY(QVariantList changelog READ changelog NOTIFY changed)

public:
    explicit Updates(const QString &flake, QObject *parent = nullptr);
    bool available() const { return m_available; }
    QString state() const { return m_state; }
    bool fresh() const { return m_fresh; }
    qint64 installed() const { return m_installed; }
    qint64 newest() const { return m_newest; }
    QVariantList changelog() const { return m_changelog; }
    Q_INVOKABLE void check();

    static QVariantList read(const QString &text, const QString &installed);

signals:
    void changed();

private:
    QJsonObject source() const; // the input in flake.lock: locked, original
    void finish(const QByteArray &answer);

    QString m_flake;
    bool m_available = false;
    QString m_state = QStringLiteral("idle");
    bool m_fresh = false;
    qint64 m_installed = 0;
    qint64 m_newest = 0;
    QVariantList m_changelog;
    QProcess *m_process = nullptr;
};
