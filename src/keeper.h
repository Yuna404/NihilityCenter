#pragma once

#include <QDateTime>
#include <QObject>
#include <QStringList>
#include <QVariantList>

#include <filesystem>
#include <functional>
#include <vector>

// Copies of the files that the user changes or deletes, so that they can come back.
// A copy shares its content with the file (FICLONE): it takes no place until the file changes. Needs btrfs or XFS.
// The folders on the disk are the index: <root>/v/<path from the home>/<second of the copy>, and "gone" once it is deleted.
class KeptFiles {
public:
    struct Limits {
        qint64 file = 200'000'000; // a bigger file is not kept
        qint64 old = 10'000'000'000; // what the replaced and deleted files take, all together
        qint64 free = 5'000'000'000; // below it, no new copy
        int days = 30; // after it was replaced or deleted
    };
    struct Version {
        qint64 id = 0; // second of the copy
        qint64 saved = 0; // second of the last change in the file
        qint64 size = 0;
    };
    struct File {
        std::string path; // from the home
        std::vector<Version> versions; // newest first
        qint64 gone = 0; // when it was seen missing
    };
    struct Pass {
        int kept = 0;
        QStringList refused; // folders on another disk
        bool full = false;
        bool busy = false; // another program does it now
    };

    KeptFiles(const std::filesystem::path &home, const std::filesystem::path &root)
        : m_home(home)
        , m_root(root)
    {
    }

    bool possible() const; // whether the disk can share the content of two files
    Pass pass(const QStringList &folders, qint64 now, const Limits &limits) const;
    std::vector<File> files() const;
    File file(const std::string &path) const;
    // The first folder above it that is missing too, from the home. Empty when its folder is there.
    std::string missingFolder(const std::string &path) const;
    // What is there now is kept first. Empty: done, else "busy", "unreadable" or "taken".
    QString restore(const std::string &path, qint64 id, qint64 now) const;
    bool copyTo(const std::string &path, qint64 id, const std::filesystem::path &target) const;
    std::filesystem::path place(const std::string &path, qint64 id) const;
    bool forget(const std::string &path) const; // a file or a folder, its copies only
    bool forgetAll() const;

private:
    std::filesystem::path store(const std::string &path) const { return m_root / "v" / path; }
    bool keep(const std::string &path, qint64 now, int *error) const;
    void clean(std::vector<File> files, qint64 now, const Limits &limits) const;
    void drop(const std::string &path, const std::string &name) const;

    std::filesystem::path m_home;
    std::filesystem::path m_root;
};

// The page "Yesterday's files" of Nihility Center. The copies are made by a timer (nix/module.nix).
class Keeper : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool possible READ possible NOTIFY changed)
    Q_PROPERTY(bool on READ on NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // path, name, home ("~/Documents"), state ("" or "refused")
    Q_PROPERTY(QVariantList folders READ folders NOTIFY changed)
    // files, old (bytes of what was replaced or deleted), last (date of the last pass), full
    Q_PROPERTY(QVariantMap summary READ summary NOTIFY changed)

public:
    explicit Keeper(QObject *parent = nullptr);

    bool possible() const { return m_possible; }
    bool on() const;
    bool busy() const { return m_busy; }
    QVariantList folders() const;
    QVariantMap summary() const;

    Q_INVOKABLE void setOn(bool on);
    Q_INVOKABLE QString addFolder(const QString &url); // the problem, or nothing
    Q_INVOKABLE void removeFolder(const QString &path); // with its copies
    // A pass now, then the list.
    Q_INVOKABLE void refresh();
    // Newest first: path, name, folder, gone, date, count. A deleted folder is one line: whole, and count is its files.
    Q_INVOKABLE QVariantList find(const QString &text, bool gone) const;
    // Newest first: id, date, size, current.
    Q_INVOKABLE QVariantList versions(const QString &path) const;
    // kind ("image", "text" or ""), url, text
    Q_INVOKABLE QVariantMap preview(const QString &path, double id) const;
    Q_INVOKABLE void openCopy(const QString &path, double id) const;
    Q_INVOKABLE void restore(const QString &path, double id);
    Q_INVOKABLE void restoreFolder(const QString &path);
    Q_INVOKABLE void forget(const QString &path);
    Q_INVOKABLE void forgetAll();

    // nihility-center --keep-files
    static int run();

signals:
    void changed();
    void restored(const QString &path, const QString &problem);

private:
    void work(const std::function<void()> &job, const std::function<void()> &done = {});

    KeptFiles m_kept;
    std::vector<KeptFiles::File> m_files;
    bool m_possible = false;
    bool m_busy = false;
};
