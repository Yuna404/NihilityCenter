#pragma once

#include <QCryptographicHash>
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QVariant>

#include <memory>

class QNetworkReply;
class QProcess;

// The Protons of Nihility Gaming: finds their versions online, and puts them in the folder where Steam looks for them.
// Heroic and Lutris read the same folder. Nothing here changes the system, so there is no rebuild.
class Protons : public QObject {
    Q_OBJECT
    // id, place ("first", "good" or "other"), page, state ("", "loading", "ready" or "offline"), versions, own (the installed ones)
    Q_PROPERTY(QVariantList families READ families NOTIFY changed)
    Q_PROPERTY(bool steam READ steam NOTIFY changed)
    // The builds for recent processors work on this computer.
    Q_PROPERTY(bool recent READ recent CONSTANT)
    // "idle", "downloading", "unpacking", "done" or "failed"
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)
    Q_PROPERTY(QString subject READ subject NOTIFY stateChanged) // the file that is installed
    Q_PROPERTY(QString owner READ owner NOTIFY stateChanged) // its family
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)

public:
    // Another list is only for the checks.
    explicit Protons(QObject *parent = nullptr, const QString &list = {});
    ~Protons() override;

    QVariantList families() const;
    bool steam() const { return !steamFolder().isEmpty(); }
    bool recent() const { return m_recent; }
    QString state() const { return m_state; }
    QString problem() const { return m_problem; }
    QString subject() const { return m_file; }
    QString owner() const { return m_owner; }
    double progress() const { return m_progress; }
    bool busy() const { return m_state == QLatin1StringView("downloading") || m_state == QLatin1StringView("unpacking"); }

    // The versions of the families in this place. The answers are kept for an hour.
    Q_INVOKABLE void load(const QStringList &places, bool again = false);
    Q_INVOKABLE void install(const QString &family, const QString &file);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void acknowledge();
    // How many games of Steam were set on this one.
    Q_INVOKABLE int users(const QString &folder) const;
    Q_INVOKABLE void remove(const QString &folder);

    // The folder of Steam, or nothing before its first start: creating it would break its installation.
    static QString steamFolder();
    static QString toolsFolder();

    struct Family {
        QString id;
        QString place;
        QString page;
        QUrl releases;
        QString downloads; // where all its files must be
        QRegularExpression strip;
        QRegularExpression folder;
        QString state;
        QVariantList versions;
    };
    // The answer of GitHub or Gitea: only what can be installed here, the newest first.
    static QVariantList read(const Family &family, const QByteArray &answer);

signals:
    void changed();
    void stateChanged();
    void progressChanged();

private:
    void fetch(Family *family);
    QVariantList own(const Family &family) const;
    void check(const QString &sumFile);
    void download();
    void unpack();
    void place();
    void clean();
    void setState(const QString &state, const QString &problem = {});

    QNetworkAccessManager m_network;
    QList<Family> m_families;
    bool m_recent = false;

    QString m_state = QStringLiteral("idle");
    QString m_problem;
    QString m_owner;
    QString m_file;
    QUrl m_url;
    qint64 m_size = 0;
    QByteArray m_expected;
    double m_progress = 0;
    QFile m_output;
    std::unique_ptr<QCryptographicHash> m_hash;
    std::unique_ptr<QTemporaryDir> m_work;
    QNetworkReply *m_reply = nullptr;
    QProcess *m_process = nullptr;
};
