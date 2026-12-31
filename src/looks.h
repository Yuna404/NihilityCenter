#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariant>

#include <functional>

// Whole looks: wallpaper, colors, folders, pointer, spaces and animations, under one name.
// A look only holds values and one picture, never a command, a script or a path. So the one of somebody else is safe to open.
class Looks : public QObject {
    Q_OBJECT
    // "id", "name", "picture", "dots", "received", "shell", "compositor", "icons", "iconsHere", "pointer", "pointerHere", "sameShell", "wallColors"
    Q_PROPERTY(QVariantList looks READ looks NOTIFY changed)
    Q_PROPERTY(QString current READ current NOTIFY changed) // the last one that was put on
    Q_PROPERTY(bool canReturn READ canReturn NOTIFY changed)
    // What is happening: "", "save", "apply", "export" or "import"
    Q_PROPERTY(QString busy READ busy NOTIFY changed)
    // "", "shell", "disk", "file", "big" or "newer"
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    // What the last look asked for and that is not here: "wallpaper", "colors", "icons", "pointer", "settings"
    Q_PROPERTY(QStringList missed READ missed NOTIFY changed)
    Q_PROPERTY(QString sent READ sent NOTIFY changed) // the file that was just written

public:
    // The settings of the compositor that make a look.
    struct Desk {
        QString name;
        std::function<QVariantMap()> read;
        // Gives what it could not use. The values of somebody else are kept within the limits.
        std::function<QStringList(const QVariantMap &, bool foreign)> write;
    };
    Looks(const QString &shell, const Desk &desk, QObject *parent = nullptr);

    QVariantList looks() const { return m_looks; }
    QString current() const { return m_current; }
    bool canReturn() const;
    QString busy() const { return m_busy; }
    QString problem() const { return m_problem; }
    QStringList missed() const { return m_missed; }
    QString sent() const { return m_sent; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void save(const QString &name, const QStringList &dots);
    Q_INVOKABLE void apply(const QString &id);
    Q_INVOKABLE void goBack(); // to what was there before the last one
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void send(const QString &id, const QUrl &file);
    Q_INVOKABLE void receive(const QUrl &file);
    Q_INVOKABLE static QString fileName(const QString &name);

    // ---- Without the window ---- //

    static QString folder();
    // Only what a look can hold, with the right kinds. The rest is left out.
    static QJsonObject clean(const QJsonObject &look);
    // The same pixels without anything else: no place, no date, no device.
    static QByteArray bare(const QByteArray &picture);
    static QByteArray pack(const QString &id);
    static QString unpack(const QByteArray &file, QString *id); // gives the problem

signals:
    void changed();

private:
    struct Result {
        QString problem;
        QStringList missed;
        QString id;
    };
    static QJsonObject capture(const QString &shell, bool *good);
    static QStringList wear(const QString &shell, const QJsonObject &look, const QString &id);
    void run(const QString &what, const std::function<Result()> &work, const std::function<void(const Result &)> &done);
    void put(const QJsonObject &look, const QString &id, const QString &current);

    const QString m_shell;
    const Desk m_desk;
    QVariantList m_looks;
    QString m_current;
    QString m_busy;
    QString m_problem;
    QStringList m_missed;
    QString m_sent;
};
