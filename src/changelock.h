#pragma once

#include <QFile>
#include <QString>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

// Only one application of the family changes the system at a time: each one is its own process.
// The kernel gives the lock back when the process ends, even after a crash.
class ChangeLock {
public:
    explicit ChangeLock(const QString &path)
        : m_path(path)
    {
    }
    ~ChangeLock() { release(); }
    ChangeLock(const ChangeLock &) = delete;
    ChangeLock &operator=(const ChangeLock &) = delete;

    bool held() const { return m_file >= 0; }
    bool take()
    {
        if (held())
            return true;
        m_file = ::open(QFile::encodeName(m_path).constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (m_file >= 0 && ::flock(m_file, LOCK_EX | LOCK_NB) != 0)
            release();
        return held();
    }
    void release()
    {
        if (held())
            ::close(m_file);
        m_file = -1;
    }

private:
    QString m_path;
    int m_file = -1;
};
