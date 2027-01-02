#include "report.h"

#include "nixerror.h"
#include "store.h"
#include "updates.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QSysInfo>

#include <cmath>

#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

QString read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
}

QString line(const QString &path, const QString &start)
{
    for (const QString &text : read(path).split(u'\n'))
        if (text.startsWith(start))
            return text.sliced(start.size()).remove(u':').trimmed();
    return {};
}

// "Navi 31 [Radeon RX 7900 XT] (1002:744c, amdgpu)", one for each card.
QStringList cards()
{
    QStringList cards;
    const QDir folder(u"/sys/class/drm"_s);
    static const QRegularExpression card(u"^card\\d+$"_s);
    for (const QString &name : folder.entryList(QDir::Dirs).filter(card)) {
        const QString device = folder.filePath(name + u"/device"_s);
        const QString address = QFileInfo(device).canonicalFilePath().section(u'/', -1);
        const QString driver = QFileInfo(device + u"/driver"_s).canonicalFilePath().section(u'/', -1);
        QString model = line(u"/proc/driver/nvidia/gpus/"_s + address + u"/information"_s, u"Model"_s);
        // The name that udev found in its own list.
        if (model.isEmpty())
            model = line(u"/run/udev/data/+pci:"_s + address, u"E:ID_MODEL_FROM_DATABASE="_s);
        const QString version = driver == "nvidia"_L1 ? read(u"/sys/module/nvidia/version"_s) : QString();
        cards << u"%1 (%2:%3, %4)"_s.arg(model.isEmpty() ? u"?"_s : model, read(device + u"/vendor"_s).remove(u"0x"_s), read(device + u"/device"_s).remove(u"0x"_s), (driver + u' ' + version).trimmed());
    }
    return cards;
}

QString space(const QString &path)
{
    const QStorageInfo disk(path);
    const auto size = [](qint64 bytes) { return QString::number(bytes / 1073741824.0, 'f', 1); };
    return size(disk.bytesAvailable()) + u" / "_s + size(disk.bytesTotal()) + u" GiB"_s;
}

} // namespace

Report::Report(const Store *store, const Updates *updates, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_updates(updates)
{
}

QString Report::said() const
{
    return NixError::lastTry(m_store->log(), m_store->problem() == "activation"_L1);
}

QVariantMap Report::cause() const
{
    const QString problem = m_store->problem();
    if (m_store->state() != "failed"_L1 || !QStringList { u"build"_s, u"download"_s, u"activation"_s, u"half"_s, u"copy"_s }.contains(problem))
        return {};
    NixError::Cause cause = NixError::find(said(), [this](const QString &stored, const QString &name) {
        const QString text = read(stored);
        return !text.isEmpty() && text == read(m_store->flake() + u'/' + name);
    });
    if (cause.key.isEmpty() && (problem == "half"_L1 || problem == "copy"_L1))
        return {};
    return { { u"key"_s, cause.key.isEmpty() ? u"unknown"_s : cause.key }, { u"subject"_s, cause.subject }, { u"place"_s, cause.place } };
}

QString Report::text(const QString &shown) const
{
    const auto date = [](const QJsonObject &source) {
        return QDateTime::fromSecsSinceEpoch(source["locked"_L1]["lastModified"_L1].toInteger()).toString(Qt::ISODate).first(10) + u" ("_s + source["locked"_L1]["rev"_L1].toString().first(7) + u')';
    };
    QProcess nix;
    nix.start(u"nix"_s, { u"--version"_s });
    nix.waitForFinished(2000);
    const QString memory = line(u"/proc/meminfo"_s, u"MemTotal"_s).section(u' ', 0, 0);

    const QString task = m_store->settingUp() ? u"setup"_s : m_store->restoring() ? u"restore"_s : m_store->task().isEmpty() ? u"apps"_s : m_store->task();
    QStringList lines;
    if (!shown.isEmpty())
        lines = { QGuiApplication::applicationDisplayName() + u": "_s + task + u", "_s + m_store->state() + (m_store->problem().isEmpty() ? QString() : u" ("_s + m_store->problem() + u')'), shown.trimmed(), {} };
    if (const QJsonObject source = m_updates->source(); !source.isEmpty())
        lines << u"NihilityOS: "_s + date(source);
    lines << u"NixOS: "_s + read(u"/run/current-system/nixos-version"_s)
          << u"Linux: "_s + QSysInfo::kernelVersion()
          << u"Nix: "_s + QString::fromUtf8(nix.readAllStandardOutput()).trimmed().section(u' ', -1)
          << u"Session: "_s + QStringList { qEnvironmentVariable("XDG_CURRENT_DESKTOP"), qEnvironmentVariable("XDG_SESSION_TYPE"), m_store->shell() }.filter(QRegularExpression(u"."_s)).join(u", "_s);
    for (const QString &card : cards())
        lines << u"GPU: "_s + card;
    lines << u"CPU: "_s + line(u"/proc/cpuinfo"_s, u"model name"_s)
          << u"RAM: "_s + QString::number(memory.toDouble() / 1048576, 'f', 1) + u" GiB"_s
          << u"/nix: "_s + space(u"/nix"_s);
    if (QFileInfo::exists(u"/boot"_s))
        lines << u"/boot: "_s + space(u"/boot"_s);
    QStringList names { qEnvironmentVariable("USER"), QSysInfo::machineHostName(), m_store->host() };
    if (const passwd *person = ::getpwuid(::getuid()))
        names << QString::fromLocal8Bit(person->pw_name) << QString::fromLocal8Bit(person->pw_gecos).section(u',', 0, 0).split(u' ');
    // Cleaned before it is cut: half a key does not look like a key anymore.
    if (const QString log = shown.isEmpty() ? QString() : NixError::excerpt(NixError::clean(said(), names)); !log.isEmpty())
        lines << QString() << u"```"_s << log << u"```"_s;
    return NixError::clean(lines.join(u'\n'), names) + u'\n';
}

QVariantMap Report::parts() const
{
    // "Intel(R) Core(TM) i7-9700K CPU @ 3.60GHz", "AMD Ryzen 7 7800X3D 8-Core Processor"
    static const QRegularExpression noise(u"\\((?:R|TM)\\)| CPU\\b| @ .*$| \\S+-Core Processor.*$| Processor$| w(?:ith|/) Radeon.*$"_s, QRegularExpression::CaseInsensitiveOption);
    QString processor = line(u"/proc/cpuinfo"_s, u"model name"_s).remove(noise).simplified();
    QStringList screens;
    for (const QString &card : cards()) {
        // "Navi 31 [Radeon RX 7900 XT] (1002:744c, amdgpu)"
        QString name = card.left(card.lastIndexOf(" ("_L1));
        if (const qsizetype from = name.lastIndexOf(u'['), to = name.lastIndexOf(u']'); from >= 0 && to > from)
            name = name.sliced(from + 1, to - from - 1);
        if (name != "?"_L1)
            screens << name;
    }
    // The system keeps a little of it: 62.7 is a computer of 64.
    const double memory = line(u"/proc/meminfo"_s, u"MemTotal"_s).section(u' ', 0, 0).toDouble() / 1048576;
    const int step = memory > 6 ? 4 : 1;
    return { { u"processor"_s, processor }, { u"card"_s, screens.join(u" + "_s) }, { u"memory"_s, int(std::ceil(memory / step)) * step } };
}

void Report::copy(const QString &shown) const
{
    QGuiApplication::clipboard()->setText(text(shown));
}
