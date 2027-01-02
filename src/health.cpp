#include "health.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QtConcurrentRun>

#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

QVariantMap check(const QString &id, const QString &state, QVariantMap more = {})
{
    more.insert(u"id"_s, id);
    more.insert(u"state"_s, state);
    return more;
}

QByteArray line(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray();
}

// Null when the program is not there, or does not answer.
QByteArray ask(const QString &program, const QStringList &arguments)
{
    QProcess process;
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, arguments);
    if (!process.waitForFinished(10000)) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    return process.exitStatus() == QProcess::NormalExit ? process.readAllStandardOutput() : QByteArray();
}

QMap<QDBusObjectPath, Health::Interfaces> drives()
{
    qDBusRegisterMetaType<Health::Interfaces>();
    qDBusRegisterMetaType<QMap<QDBusObjectPath, Health::Interfaces>>();
    const QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.UDisks2"_s, u"/org/freedesktop/UDisks2"_s, u"org.freedesktop.DBus.ObjectManager"_s, u"GetManagedObjects"_s);
    const QDBusReply<QMap<QDBusObjectPath, Health::Interfaces>> reply = QDBusConnection::systemBus().call(call, QDBus::Block, 10000);
    return reply.isValid() ? reply.value() : QMap<QDBusObjectPath, Health::Interfaces>();
}

QVariantList all()
{
    QVariantList list;
    QStringList seen;
    for (const QString &path : { u"/"_s, u"/home"_s }) {
        const QStorageInfo disk(path);
        // Parts of one btrfs share their room.
        if (const QString device = QString::fromUtf8(disk.device()); disk.isValid() && !seen.contains(device)) {
            seen << device;
            list << Health::space(path, disk.bytesAvailable(), disk.bytesTotal());
        }
    }
    list << Health::disks(drives()) << Health::damage(u"/sys/fs/btrfs"_s);
    // "[]" when all is well: an empty answer means that nobody knows.
    const QStringList failed { u"--failed"_s, u"--output=json"_s };
    const QByteArray system = ask(u"systemctl"_s, failed);
    if (!system.isEmpty()) {
        const QVariantList stopped = Health::services(system, false) + Health::services(ask(u"systemctl"_s, QStringList { u"--user"_s } + failed), true);
        list << (stopped.isEmpty() ? QVariantList { check(u"services"_s, u"good"_s) } : stopped);
    }
    // It says nothing at all without a crash, so its absence is looked for first.
    if (!QStandardPaths::findExecutable(u"coredumpctl"_s).isEmpty()) {
        const QVariantList crashes = Health::crashes(ask(u"coredumpctl"_s, { u"list"_s, u"--json=short"_s, u"--since=-7days"_s }), ::getuid());
        list << (crashes.isEmpty() ? QVariantList { check(u"crashes"_s, u"good"_s) } : crashes);
    }
    list << Health::battery(u"/sys/class/power_supply"_s);
    return list;
}

} // namespace

QVariantMap Health::space(const QString &name, qint64 free, qint64 size)
{
    constexpr qint64 giga = 1'000'000'000;
    // An update of the system needs about 10 GB for a moment.
    const QString state = free < 5 * giga ? u"bad"_s : free < 15 * giga || free < size / 20 ? u"note"_s : u"good"_s;
    return check(u"space"_s, state, { { u"name"_s, name }, { u"value"_s, double(free) } });
}

QVariantList Health::disks(const QMap<QDBusObjectPath, Interfaces> &objects)
{
    QVariantList list;
    bool known = false;
    for (const Interfaces &object : objects) {
        const QVariantMap ata = object[u"org.freedesktop.UDisks2.Drive.Ata"_s];
        const QVariantMap nvme = object[u"org.freedesktop.UDisks2.NVMe.Controller"_s];
        QString problem;
        // 0: never read, the other values mean nothing.
        if (ata[u"SmartUpdated"_s].toULongLong() > 0) {
            known = true;
            if (ata[u"SmartFailing"_s].toBool())
                problem = u"failing"_s;
        }
        if (nvme[u"SmartUpdated"_s].toULongLong() > 0) {
            known = true;
            const QStringList warnings = nvme[u"SmartCriticalWarning"_s].toStringList();
            if (!warnings.isEmpty())
                problem = warnings == QStringList { u"temperature"_s } ? u"hot"_s : u"failing"_s;
        }
        if (!problem.isEmpty())
            list << check(u"disk-"_s + problem, problem == "hot"_L1 ? u"note"_s : u"bad"_s, { { u"name"_s, object[u"org.freedesktop.UDisks2.Drive"_s][u"Model"_s].toString().simplified() } });
    }
    if (known && list.isEmpty())
        list << check(u"disks"_s, u"good"_s);
    return list;
}

QVariantList Health::damage(const QString &folder)
{
    QVariantList list;
    for (const QString &disk : QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString parts = folder + u'/' + disk + u"/devinfo"_s;
        qint64 errors = 0;
        for (const QString &part : QDir(parts).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            for (const QByteArray &count : line(parts + u'/' + part + u"/error_stats"_s).split('\n'))
                errors += count.simplified().split(' ').last().toLongLong();
        if (errors > 0)
            list << check(u"damage"_s, u"note"_s, { { u"name"_s, disk }, { u"value"_s, double(errors) } });
    }
    return list;
}

QVariantList Health::services(const QByteArray &json, bool user)
{
    QVariantList list;
    for (const QJsonValue &value : QJsonDocument::fromJson(json).array()) {
        const QString unit = value[u"unit"_s].toString();
        // Of a user, app- and run- are applications that were closed the hard way.
        if (!unit.endsWith(u".service"_s) || (user && (unit.startsWith(u"app-"_s) || unit.startsWith(u"run-"_s))))
            continue;
        const QString name = value[u"description"_s].toString();
        list << check(u"service"_s, u"bad"_s, { { u"name"_s, name.isEmpty() ? unit : name }, { u"unit"_s, unit }, { u"user"_s, user } });
    }
    return list;
}

// Once can happen. Three times in a week is a problem of the application.
QVariantList Health::crashes(const QByteArray &json, uint user)
{
    QMap<QString, int> counts;
    for (const QJsonValue &value : QJsonDocument::fromJson(json).array()) {
        if (value[u"uid"_s].toInteger(-1) != qint64(user))
            continue;
        // The wrappers of Nix: ".firefox-wrapped".
        static const QRegularExpression wrapper(u"^\\.(.+?)(-wrapped)+_*$"_s);
        QString name = QFileInfo(value[u"exe"_s].toString()).fileName();
        if (const auto match = wrapper.match(name); match.hasMatch())
            name = match.captured(1);
        if (!name.isEmpty())
            ++counts[name];
    }
    QVariantList list;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it)
        if (it.value() >= 3)
            list << check(u"crash"_s, u"note"_s, { { u"name"_s, it.key() }, { u"value"_s, it.value() } });
    return list;
}

QVariantList Health::battery(const QString &folder)
{
    QVariantList list;
    for (const QString &name : QDir(folder).entryList({ u"BAT*"_s }, QDir::Dirs | QDir::NoDotAndDotDot))
        for (const QString &kind : { u"energy"_s, u"charge"_s }) {
            const QString path = folder + u'/' + name + u'/' + kind;
            const double design = line(path + u"_full_design"_s).toDouble();
            const double full = line(path + u"_full"_s).toDouble();
            if (design <= 0 || full <= 0)
                continue;
            const int percent = qMin(100, qRound(100 * full / design));
            list << check(u"battery"_s, percent < 60 ? u"note"_s : u"good"_s, { { u"name"_s, name }, { u"value"_s, percent } });
            break;
        }
    return list;
}

Health::Health(QObject *parent)
    : QObject(parent)
{
}

void Health::look()
{
    if (m_busy)
        return;
    m_busy = true;
    emit changed();
    auto *watcher = new QFutureWatcher<QVariantList>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        m_checks = watcher->result();
        m_busy = false;
        watcher->deleteLater();
        emit changed();
    });
    watcher->setFuture(QtConcurrent::run(all));
}

void Health::startAgain(const QString &unit, bool user)
{
    auto *process = new QProcess(this);
    const auto end = [this, process] {
        process->deleteLater();
        look();
    };
    connect(process, &QProcess::finished, this, end);
    connect(process, &QProcess::errorOccurred, this, [end](QProcess::ProcessError error) { if (error == QProcess::FailedToStart) end(); });
    process->start(u"systemctl"_s, (user ? QStringList { u"--user"_s } : QStringList()) + QStringList { u"restart"_s, u"--"_s, unit });
}
