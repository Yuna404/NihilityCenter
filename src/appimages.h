#pragma once

#include "store.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantList>

#include <memory>

class QNetworkReply;

// Applications made of one file. They live in the home folder and never touch the system:
// a broken one cannot stop a rebuild. The list of the configuration remembers the exact file and its hash,
// so another computer gets the same ones.
class AppImages : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    // "idle", "downloading", "installing", "done", "current" (nothing newer) or "failed"
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)
    Q_PROPERTY(QString subject READ subject NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)

public:
    explicit AppImages(Store *store, QObject *parent = nullptr);
    ~AppImages() override;

    // Each application has its folder there, with its files in "app".
    static QString folder();
    bool available() const;
    QVariantList items() const { return m_items; }
    QString state() const { return m_state; }
    QString problem() const { return m_problem; }
    // The name of the application, or of the file as long as it is not known.
    QString subject() const { return m_subject; }
    // From 0 to 1, negative when the size is unknown.
    double progress() const { return m_progress; }
    bool unsaved() const { return m_unsaved; }
    bool busy() const { return m_state == QLatin1String("downloading") || m_state == QLatin1String("installing"); }

    // Deletes what an interrupted installation left, and reads the installed applications.
    void start();
    Q_INVOKABLE void addFile(const QUrl &file);
    Q_INVOKABLE void addLink(const QString &text);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void acknowledge();
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE bool open(const QString &id) const;
    // Takes the newest file of the link.
    Q_INVOKABLE void update(const QString &id);
    // Downloads the exact file of the list again.
    Q_INVOKABLE void restore(const QString &id);
    // Once, when the window opens: everything that the list has and this computer does not.
    Q_INVOKABLE void restoreAll();
    Q_INVOKABLE void add(const QVariantList &entries);

signals:
    void changed();
    void stateChanged();
    void progressChanged();

private:
    void reload();
    void record();
    bool prepare(const QString &subject, const QString &link);
    void begin(const QString &link);
    void findRelease(const QUrl &page, bool all = false);
    void readRelease(const QUrl &page, const QJsonDocument &answer, bool all);
    QVariantMap item(const QString &id) const;
    void restoreNext();
    void clean();
    void download(const QUrl &url);
    void unpack(const QString &file);
    void place();
    void setProgress(double value);
    void setState(const QString &state, const QString &problem = {});
    void fail(const QString &problem);

    Store *m_store;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QPointer<QProcess> m_process;
    std::unique_ptr<QTemporaryDir> m_work;
    QFile m_file;
    QVariantList m_items;
    QString m_state = QStringLiteral("idle");
    QString m_problem;
    QString m_subject;
    QString m_link; // given by the user, where the updates come from
    QString m_exact; // the file itself
    QString m_id; // the application that is updated or restored
    QString m_expected; // hash that the file must have
    QString m_current; // hash of the installed file
    QString m_sum;
    QCryptographicHash m_hash { QCryptographicHash::Sha256 };
    bool m_restoring = false;
    bool m_restored = false;
    QStringList m_queue;
    QHash<QString, QString> m_problems; // why an application could not come back
    double m_progress = -1;
    bool m_unsaved = false;
};
