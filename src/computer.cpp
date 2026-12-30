#include "computer.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QSysInfo>

#include <sys/stat.h>

using namespace Qt::StringLiterals;

// A new kernel is only used after a restart.
static bool needsRestart()
{
    for (const QString &part : { u"/kernel"_s, u"/initrd"_s, u"/kernel-modules"_s }) {
        const QString used = QFileInfo(u"/run/booted-system"_s + part).canonicalFilePath();
        const QString wanted = QFileInfo(u"/run/current-system"_s + part).canonicalFilePath();
        if (!used.isEmpty() && !wanted.isEmpty() && used != wanted)
            return true;
    }
    return false;
}

QVariantMap Computer::read() const
{
    QFile version(u"/run/current-system/nixos-version"_s);
    const QString build = version.open(QIODevice::ReadOnly) ? QString::fromUtf8(version.readAll()).trimmed() : QString();

    // The profile is a link such as "system-55-link", made when this generation was installed.
    const QString profile = u"/nix/var/nix/profiles/"_s;
    const QString link = QFile::symLinkTarget(profile + u"system"_s);
    static const QRegularExpression pattern(u"system-(\\d+)-link$"_s);
    struct stat info {};
    QDateTime date;
    if (!link.isEmpty() && ::lstat(QFile::encodeName(link).constData(), &info) == 0)
        date = QDateTime::fromSecsSinceEpoch(info.st_mtime);

    const QStorageInfo disk(u"/nix"_s);
    return { { u"name"_s, QSysInfo::prettyProductName() }, { u"version"_s, build }, { u"host"_s, QSysInfo::machineHostName() },
        { u"kernel"_s, QSysInfo::kernelVersion() }, { u"generation"_s, pattern.match(link).captured(1) }, { u"date"_s, date },
        { u"free"_s, double(disk.bytesAvailable()) }, { u"size"_s, double(disk.bytesTotal()) }, { u"restart"_s, needsRestart() } };
}
