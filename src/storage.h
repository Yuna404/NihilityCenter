#pragma once

#include <QObject>
#include <QProcess>
#include <QVariantMap>

// What uses the space of the disks, and the old versions of the system.
class Storage : public QObject {
    Q_OBJECT
    // The sizes take a while: they are kept from one time to the next.
    // date, store, home, flatpak, unused (what the store can give back), folders (the biggest ones of the user: name, path, size)
    Q_PROPERTY(QVariantMap sizes READ sizes NOTIFY changed)
    Q_PROPERTY(bool measuring READ measuring NOTIFY changed)

public:
    explicit Storage(QObject *parent = nullptr);
    ~Storage() override;

    QVariantMap sizes() const { return m_sizes; }
    bool measuring() const { return m_process != nullptr; }
    bool emptying() const { return m_emptying; }

    // path, name, size, free, "main" for the one of the system, first, and "fixed" when nothing can be written on it.
    Q_INVOKABLE QVariantList disks() const;
    // Newest first: number, date, version, state, "chosen" for the one the computer starts with,
    // "newer" for the ones after it, and "kept" when it holds its own flake.lock.
    // state: "now" (the system that runs), "next" (after a restart), "booted" (the computer started with it) or "".
    // Only the last kind can be deleted.
    Q_INVOKABLE QVariantList generations() const;
    // How many of them the user keeps: 0 for all, -1 when nothing was chosen.
    Q_INVOKABLE int limit() const;
    // The numbers that would go away with this limit. The ones in use and the one of before always stay, and count.
    Q_INVOKABLE QStringList beyond(int limit) const;
    // Of the disk of the system: method ("zstd", or "" when it is off), saved (bytes, measured) and date. Empty when it is not btrfs.
    Q_INVOKABLE QVariantMap compression() const;
    // The answer of compsize.
    void keepCompression(const QString &answer);
    // Whether Nix already keeps identical files only once, by itself.
    Q_INVOKABLE bool optimised() const;
    Q_INVOKABLE void measure();
    Q_INVOKABLE void open(const QString &path) const;
    // Files of the user, gone for good.
    Q_INVOKABLE bool trashFilled() const;
    Q_INVOKABLE void emptyTrash();

signals:
    void changed();
    void trashEmptied(bool gone); // false: something stayed

private:
    bool m_emptying = false; // the trash
    void next();
    void write() const;
    void read(const QString &key, const QByteArray &output);

    QVariantMap m_sizes;
    QVariantMap m_found;
    QStringList m_queue;
    QProcess *m_process = nullptr;
};
