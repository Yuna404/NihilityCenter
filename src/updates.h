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
    // The versions of the changelog, in the language of the interface: { title, lines: [{ text, point }], fresh }.
    // The fresh ones are not on this computer yet.
    Q_PROPERTY(QVariantList changelog READ changelog NOTIFY changed)
    // The system can download the next version in advance, and the person asked for it.
    Q_PROPERTY(bool canPrepare READ canPrepare CONSTANT)
    Q_PROPERTY(bool prepare READ prepare WRITE setPrepare NOTIFY prepareChanged)

public:
    explicit Updates(const QString &flake, QObject *parent = nullptr);
    QJsonObject source() const; // the input in flake.lock: locked, original
    bool available() const { return m_available; }
    QString state() const { return m_state; }
    bool fresh() const { return m_fresh; }
    QString version() const { return m_version; } // the name of the newest one, for the program only
    qint64 installed() const { return m_installed; }
    qint64 newest() const { return m_newest; }
    QVariantList changelog() const { return m_changelog; }
    bool canPrepare() const;
    bool prepare() const;
    void setPrepare(bool on);
    Q_INVOKABLE void check();

    // After a change of the language.
    void translate();

    // CHANGELOG.md (in French) and CHANGELOG.en.md, the newest and the ones of this computer.
    struct Texts {
        QString french;
        QString english;
    };
    static QVariantList read(const Texts &newest, const Texts &installed, bool french);

signals:
    void changed();
    void prepareChanged();

private:
    void finish(const QByteArray &answer);

    QString m_flake;
    bool m_available = false;
    QString m_state = QStringLiteral("idle");
    bool m_fresh = false;
    QString m_version;
    qint64 m_installed = 0;
    qint64 m_newest = 0;
    Texts m_newestTexts;
    Texts m_installedTexts;
    QVariantList m_changelog;
    QProcess *m_process = nullptr;
};
