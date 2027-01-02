#pragma once

#include <QByteArray>
#include <QMap>
#include <QObject>
#include <QStringList>

// Adds the animated pointers of Windows (.ani, .cur), from a folder or a zip, to the ones of the person in ~/.icons.
// They come from strangers: nothing of them runs, a zip is read in memory, and only our own files are written.
class Pointers : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QStringList added READ added NOTIFY changed) // the themes of the last time
    Q_PROPERTY(QString problem READ problem NOTIFY changed) // "", "open", "archive", "large", "none" or "write"

public:
    using QObject::QObject;

    bool busy() const { return m_busy; }
    QStringList added() const { return m_added; }
    QString problem() const { return m_problem; }

    Q_INVOKABLE void add(const QString &address); // of a folder or a zip
    Q_INVOKABLE void acknowledge();

    // Without the threads, for the checks.
    using Files = QMap<QString, QByteArray>; // path, content: only the .ani, the .cur and the .inf
    static Files read(const QString &path, QString *problem);
    static Files unzip(const QByteArray &zip, QString *problem);
    // "arrow", "hand"... and its file, from what an install.inf says, or from the names of the files.
    static QMap<QString, QString> roles(const QStringList &files, const QString &inf, QString *name);
    // An Xcursor file in the usual sizes, or nothing when it cannot be read.
    static QByteArray convert(const QByteArray &cursor);
    static QStringList install(const QString &path, const QString &icons, QString *problem);

signals:
    void changed();
    void finished(const QStringList &themes);

private:
    bool m_busy = false;
    QStringList m_added;
    QString m_problem;
};
