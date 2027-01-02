#include "storage.h"
#include "desktop.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrl>
#include <QtConcurrentRun>

#include <algorithm>
#include <utility>

#include <sys/stat.h>

using namespace Qt::StringLiterals;

namespace {

QString kept()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/nihility-center/storage.json"_s;
}

QString trash()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/Trash"_s;
}

} // namespace

Storage::Storage(QObject *parent)
    : QObject(parent)
{
    if (QFile file(kept()); file.open(QIODevice::ReadOnly))
        m_sizes = QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
}

Storage::~Storage()
{
    if (!m_process)
        return;
    m_process->disconnect(this);
    m_process->kill();
    m_process->waitForFinished(1000);
}

QVariantList Storage::disks() const
{
    const QByteArray system = QStorageInfo(u"/nix"_s).device();
    QHash<QByteArray, QStorageInfo> found;
    for (const auto &[place, source] : mounts()) {
        if (!source.startsWith("/dev/"_L1) || source.startsWith("/dev/loop"_L1))
            continue;
        const QStorageInfo disk(place);
        const QByteArray device = disk.device();
        if (!disk.isValid() || !disk.isReady() || disk.bytesTotal() <= 0)
            continue;
        // A DVD, or the picture of a disc: always full, nothing to free there.
        if (disk.isReadOnly() && disk.bytesAvailable() <= 0)
            continue;
        // One disk can be mounted at many places: the shortest path is the best known.
        if (!found.contains(device) || disk.rootPath().size() < found[device].rootPath().size())
            found.insert(device, disk);
    }
    QVariantList disks;
    for (auto it = found.cbegin(); it != found.cend(); ++it)
        disks << QVariantMap { { u"path"_s, it->rootPath() }, { u"name"_s, it->name() }, { u"size"_s, double(it->bytesTotal()) },
            { u"free"_s, double(it->bytesAvailable()) }, { u"main"_s, it.key() == system }, { u"fixed"_s, it->isReadOnly() } };
    std::sort(disks.begin(), disks.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap first = a.toMap();
        const QVariantMap second = b.toMap();
        if (first[u"main"_s] != second[u"main"_s])
            return first[u"main"_s].toBool();
        return first[u"path"_s].toString() < second[u"path"_s].toString();
    });
    return disks;
}

QVariantList Storage::generations() const
{
    const QFileInfo profile(qEnvironmentVariable("NIHILITY_CENTER_PROFILE", u"/nix/var/nix/profiles/system"_s));
    const QDir folder = profile.dir();
    const QString current = QFileInfo(QFile::symLinkTarget(profile.filePath())).fileName();
    const QDir run(qEnvironmentVariable("NIHILITY_CENTER_RUN", u"/run"_s));
    const QString now = QFileInfo(run.filePath(u"current-system"_s)).canonicalFilePath();
    const QString booted = QFileInfo(run.filePath(u"booted-system"_s)).canonicalFilePath();
    const QRegularExpression pattern(u"^"_s + QRegularExpression::escape(profile.fileName()) + u"-(\\d+)-link$"_s);
    QVariantList generations;
    for (const QString &name : folder.entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot)) {
        const QRegularExpressionMatch match = pattern.match(name);
        if (!match.hasMatch())
            continue;
        const QString path = folder.filePath(name);
        struct stat info {};
        if (::lstat(QFile::encodeName(path).constData(), &info) != 0)
            continue;
        QFile version(path + u"/nixos-version"_s);
        const QString target = QFileInfo(path).canonicalFilePath();
        generations << QVariantMap { { u"number"_s, match.captured(1).toInt() }, { u"date"_s, QDateTime::fromSecsSinceEpoch(info.st_mtime) },
            { u"version"_s, version.open(QIODevice::ReadOnly) ? QString::fromUtf8(version.readAll()).trimmed() : QString() },
            { u"state"_s, target.isEmpty() ? QString() : target == now ? u"now"_s : name == current ? u"next"_s : target == booted ? u"booted"_s : QString() },
            { u"chosen"_s, name == current }, { u"kept"_s, QFileInfo::exists(path + u"/etc/nihility-center/flake.lock"_s) } };
    }
    std::sort(generations.begin(), generations.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()[u"number"_s].toInt() > b.toMap()[u"number"_s].toInt();
    });
    // An update that changed nothing gives two versions alike: only one is called the one in use.
    const auto inUse = [](const QVariant &item) { return item.toMap()[u"state"_s] == u"now"_s; };
    auto used = std::find_if(generations.cbegin(), generations.cend(), [&inUse](const QVariant &item) { return inUse(item) && item.toMap()[u"chosen"_s].toBool(); });
    if (used == generations.cend())
        used = std::find_if(generations.cbegin(), generations.cend(), inUse);
    const int number = used == generations.cend() ? 0 : used->toMap()[u"number"_s].toInt();
    // The ones made after the chosen one: going to them is not going back.
    bool newer = std::any_of(generations.cbegin(), generations.cend(), [](const QVariant &item) { return item.toMap()[u"chosen"_s].toBool(); });
    for (QVariant &item : generations) {
        QVariantMap entry = item.toMap();
        newer = newer && !entry[u"chosen"_s].toBool();
        if (inUse(item) && entry[u"number"_s].toInt() != number)
            entry[u"state"_s] = u"same"_s;
        entry.insert(u"newer"_s, newer);
        item = entry;
    }
    return generations;
}

// Written by nix/clean.sh and nix/activate.sh.
static int rootNumber(const QString &name, int none = 0)
{
    QFile file(qEnvironmentVariable("NIHILITY_CENTER_STATE", u"/var/lib/nihility-center"_s) + u'/' + name);
    return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed().toInt() : none;
}

int Storage::limit() const
{
    return rootNumber(u"keep"_s, -1);
}

// The same rule as "--old" in nix/clean.sh.
QStringList Storage::beyond(int limit) const
{
    if (limit <= 0)
        return {};
    const int before = rootNumber(u"before"_s);
    QStringList others;
    for (const QVariant &item : generations()) {
        const QVariantMap entry = item.toMap();
        if (!entry[u"state"_s].toString().isEmpty() || entry[u"chosen"_s].toBool() || entry[u"number"_s].toInt() == before)
            --limit;
        else
            others << entry[u"number"_s].toString();
    }
    return others.mid(std::max(0, limit));
}

void Storage::write() const
{
    QDir().mkpath(QFileInfo(kept()).path());
    if (QSaveFile file(kept()); file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(QJsonObject::fromVariantMap(m_sizes)).toJson());
        file.commit();
    }
}

// ---- Compression ---- //

QVariantMap Storage::compression() const
{
    QFile file(qEnvironmentVariable("NIHILITY_CENTER_MOUNTS", u"/proc/self/mountinfo"_s));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    // "58 29 0:43 / /nix rw,relatime - btrfs /dev/nvme0n1p2 rw,compress=zstd:3,..."
    QString place;
    QString options;
    bool btrfs = false;
    for (const QString &line : QString::fromUtf8(file.readAll()).split(u'\n', Qt::SkipEmptyParts)) {
        const QString path = line.section(u' ', 4, 4);
        const bool holds = path == "/"_L1 || path == "/nix/store"_L1 || path == "/nix"_L1;
        if (!holds || path.size() < place.size())
            continue;
        place = path;
        const QString disk = line.section(u" - "_s, 1);
        btrfs = disk.section(u' ', 0, 0) == "btrfs"_L1;
        options = disk.section(u' ', 2);
    }
    if (!btrfs)
        return {};
    static const QRegularExpression pattern(u"(?:^|,)compress(?:-force)?(?:=([a-z]+))?(?::\\d+)?(?:,|$)"_s);
    const QRegularExpressionMatch match = pattern.match(options);
    QString method = !match.hasMatch() ? QString() : match.captured(1).isEmpty() ? u"zlib"_s : match.captured(1);
    if (method == "no"_L1 || method == "none"_L1)
        method.clear();
    QVariantMap found = m_sizes[u"compression"_s].toMap();
    found.insert(u"method"_s, method);
    return found;
}

void Storage::keepCompression(const QString &answer)
{
    // "TOTAL  30%  21565440  70004736  120008704": on the disk, then without compression.
    static const QRegularExpression pattern(u"^TOTAL\\s+\\d+%\\s+(\\d+)\\s+(\\d+)\\s"_s, QRegularExpression::MultilineOption);
    const QRegularExpressionMatch match = pattern.match(answer);
    if (!match.hasMatch())
        return;
    m_sizes.insert(u"compression"_s, QVariantMap { { u"saved"_s, std::max(0.0, match.captured(2).toDouble() - match.captured(1).toDouble()) },
        { u"date"_s, QDateTime::currentSecsSinceEpoch() } });
    write();
    emit changed();
}

bool Storage::optimised() const
{
    QFile file(u"/etc/nix/nix.conf"_s);
    static const QRegularExpression pattern(u"^\\s*auto-optimise-store\\s*=\\s*true\\s*$"_s, QRegularExpression::MultilineOption);
    return file.open(QIODevice::ReadOnly) && pattern.match(QString::fromUtf8(file.readAll())).hasMatch();
}

// ---- Sizes ---- //

void Storage::measure()
{
    if (m_process)
        return;
    m_found = {};
    m_queue = { u"store"_s, u"home"_s, u"flatpak"_s, u"unused"_s };
    next();
}

void Storage::next()
{
    if (m_queue.isEmpty()) {
        m_process = nullptr;
        m_found.insert(u"date"_s, QDateTime::currentSecsSinceEpoch());
        // Measured on its own.
        if (m_sizes.contains(u"compression"_s))
            m_found.insert(u"compression"_s, m_sizes[u"compression"_s]);
        m_sizes = m_found;
        write();
        emit changed();
        return;
    }
    const QString key = m_queue.takeFirst();
    // "du" stays on one disk. What it cannot read ends in "other".
    QStringList command { u"-n"_s, u"19"_s, u"du"_s, u"-x"_s, u"-0"_s, u"--block-size=1"_s };
    if (key == "store"_L1)
        command << u"-s"_s << u"/nix/store"_s;
    else if (key == "home"_L1)
        command << u"--max-depth=3"_s << QDir::homePath();
    else if (key == "flatpak"_L1)
        command << u"-s"_s << u"/var/lib/flatpak"_s;
    else
        // Only a list: nothing is deleted. Then the size of each one, a text of one line for each.
        command = { u"-n"_s, u"19"_s, u"sh"_s, u"-c"_s, u"nix-store --gc --print-dead 2>/dev/null | grep '^/nix/store/' | xargs -r -n 2000 nix-store -q --size"_s };
    m_process = new QProcess(this);
    m_process->setStandardInputFile(QProcess::nullDevice());
    m_process->setStandardErrorFile(QProcess::nullDevice());
    connect(m_process, &QProcess::finished, this, [this, key] {
        const QByteArray output = m_process->readAllStandardOutput();
        m_process->deleteLater();
        read(key, output);
        next();
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_process->deleteLater();
        next();
    });
    m_process->start(u"nice"_s, command);
    emit changed();
}

void Storage::read(const QString &key, const QByteArray &output)
{
    if (key == "unused"_L1) {
        double total = 0;
        for (const QByteArray &line : output.split('\n'))
            total += line.toDouble();
        m_found.insert(key, total);
        return;
    }
    // These only hold other folders: what is inside says more.
    static const QStringList shelves { u".local"_s, u".local/share"_s, u".var"_s, u".var/app"_s };
    const QString home = QDir::homePath();
    QVariantList folders;
    for (const QByteArray &line : output.split('\0')) {
        const qsizetype tab = line.indexOf('\t');
        const double size = line.left(tab).toDouble();
        const QString path = QFile::decodeName(line.mid(tab + 1));
        if (tab < 0 || (key != "home"_L1) || path == home) {
            if (tab >= 0)
                m_found.insert(key, size);
            continue;
        }
        const QString name = path.mid(home.size() + 1);
        const qsizetype slash = name.lastIndexOf(u'/');
        if (!shelves.contains(name) && (slash < 0 || shelves.contains(name.left(slash))))
            folders << QVariantMap { { u"name"_s, name }, { u"path"_s, path }, { u"size"_s, size } };
    }
    if (key != "home"_L1)
        return;
    std::sort(folders.begin(), folders.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()[u"size"_s].toDouble() > b.toMap()[u"size"_s].toDouble();
    });
    m_found.insert(u"folders"_s, folders.mid(0, 10));
}

void Storage::open(const QString &path) const
{
    // A file is shown in its folder.
    if (const QFileInfo info(path); info.exists())
        QDesktopServices::openUrl(QUrl::fromLocalFile(info.isDir() ? path : info.path()));
}

// ---- Trash ---- //

bool Storage::trashFilled() const
{
    return !QDir(trash() + u"/files"_s).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
}

// A link in the trash is removed, what it shows is never touched.
void Storage::emptyTrash()
{
    if (std::exchange(m_emptying, true))
        return;
    QtConcurrent::run([] {
        bool gone = true;
        for (const QString &part : { u"/files"_s, u"/info"_s }) {
            const QDir folder(trash() + part);
            for (const QFileInfo &entry : folder.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
                gone = (entry.isDir() && !entry.isSymLink() ? removeFolder(entry.filePath()) : QFile::remove(entry.filePath())) && gone;
        }
        QFile::remove(trash() + u"/directorysizes"_s);
        return gone;
    }).then(this, [this](bool gone) {
        m_emptying = false;
        emit changed();
        emit trashEmptied(gone);
    });
}
