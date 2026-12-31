#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include <functional>
#include <memory>

class Store;

// The pictures of the flakes, of the templates and of the applications of nixpkgs that bring none: the logo of their README, two collections of icons,
// the icon of their site, then the picture of their author. Each one is found once and kept.
class Pictures : public QObject {
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    explicit Pictures(const Store *store, QObject *parent = nullptr);

    int revision() const { return m_revision; }
    // The address of the picture, or empty while it is searched and when there is none.
    Q_INVOKABLE QString find(const QString &project, const QString &label, const QString &version, const QString &name, const QString &homepage);
    // The same for "nix:...". An installed one shows its own icon. Without "search", only what is already known.
    Q_INVOKABLE QString application(const QString &key, const QString &packageName, bool search);
    // The same for an application that is only known by its names and its site.
    Q_INVOKABLE QString product(const QString &key, const QStringList &names, const QString &homepage);
    // The homepages that "homepagesWanted" asked for.
    void answer(const QStringList &keys, const QVariantMap &details);

signals:
    void changed();
    void homepagesWanted(const QStringList &keys);

private:
    struct Search {
        QString id;
        QString file; // where the picture goes, without its extension
        QList<std::function<void()>> steps; // the next places
        QList<QUrl> links; // the pictures of the current place
        bool offline = false; // one place did not answer: nothing is concluded
    };
    using Task = std::shared_ptr<Search>;

    QString kept(const QString &id, const QString &file);
    QString installed(const QString &packageName) const;
    bool save(const QString &id, const QString &file, const QByteArray &data);
    void collections(const Task &task, const QStringList &names);
    void author(const Task &task, const QString &project);
    void homepage(const Task &task, const QString &address, const QString &project, const QString &owner = {});
    void ask();
    void next(const Task &task);
    void get(const Task &task, const QUrl &url, const std::function<void(const QByteArray &, const QUrl &)> &done);
    void readme(const Task &task, const QString &project, const QString &version);
    void site(const Task &task, const QUrl &homepage);

    const Store *m_store;
    QHash<QString, Task> m_waiting; // for their homepage, by key
    QStringList m_asked; // the ones that Nix is reading
    QTimer m_settle;
    QNetworkAccessManager m_network;
    QString m_folder;
    QHash<QString, QString> m_known;
    int m_revision = 0;
};
