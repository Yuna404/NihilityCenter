#include "store.h"
#include "channels.h"
#include "forge.h"
#include "services.h"
#include "desktop.h"
#include "trial.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTimer>
#include <QVariantList>

#include <algorithm>
#include <cerrno>
#include <csignal>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

QString stateFolder()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::StateLocation);
    QDir().mkpath(folder);
    return folder;
}

// Written during a change and deleted at its end. Still there at the start: the change was interrupted.
QString journal()
{
    return stateFolder() + u"/unfinished.json"_s;
}

// Written after each change: the other applications of the family watch it.
QString lastChange()
{
    return stateFolder() + u"/last-change"_s;
}

bool writeFile(const QString &path, const QByteArray &content)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.commit();
}

// The configuration can be a folder inside a bigger repository.
bool inGit(const QString &path)
{
    QDir folder = QFileInfo(path).dir();
    do {
        if (QFileInfo::exists(folder.filePath(u".git"_s)))
            return true;
    } while (folder.cdUp());
    return false;
}

QByteArray content(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// When the kernel that comes with NihilityOS was made, in seconds. 0 without one.
qint64 kernelDate(const QByteArray &lock)
{
    const QJsonObject data = QJsonDocument::fromJson(lock).object();
    const QJsonObject nodes = data["nodes"_L1].toObject();
    const QString system = nodes[data["root"_L1].toString()]["inputs"_L1]["nihilityos"_L1].toString();
    const QString kernel = nodes[system]["inputs"_L1]["nix-cachyos-kernel"_L1].toString();
    return nodes[kernel]["locked"_L1]["lastModified"_L1].toInteger();
}

QString helper()
{
    return qEnvironmentVariable("NIHILITY_CENTER_ACTIVATE", u"nihility-center-activate"_s);
}

QString systemProfile()
{
    return qEnvironmentVariable("NIHILITY_CENTER_PROFILE", u"/nix/var/nix/profiles/system"_s);
}

// The helper goes on when the application that started it is gone, and holds this file until its end.
bool helperRuns()
{
    const QString lock = qEnvironmentVariable("NIHILITY_CENTER_RUN", u"/run"_s) + u"/nihility-center-activate.lock"_s;
    const int file = ::open(QFile::encodeName(lock).constData(), O_RDONLY | O_CLOEXEC);
    const bool taken = file >= 0 && ::flock(file, LOCK_SH | LOCK_NB) != 0 && errno == EWOULDBLOCK;
    if (file >= 0)
        ::close(file);
    return taken;
}

QByteArray hashOf(const QString &path)
{
    return QCryptographicHash::hash(content(path), QCryptographicHash::Sha256).toHex();
}

// The command of NihilityOS that changes the shell in its configuration.
QString shellHelper()
{
    return qEnvironmentVariable("NIHILITY_CENTER_SHELL", u"nihilityos-shell"_s);
}

QString sudo()
{
    return qEnvironmentVariable("NIHILITY_CENTER_SUDO", u"sudo"_s);
}

// The same application in any version: "flake:github:owner/project/commit#package" without its commit.
QString application(const QString &key)
{
    return (key.section(u'/', 0, 1) + u'#' + key.section(u'#', 1)).toLower();
}

// The name of an application for a list of changes.
QString label(const QString &key)
{
    if (!key.startsWith("flake:"_L1))
        return key.section(u':', 1);
    QString attribute = key.section(u'#', 1);
    if (attribute.startsWith("nixosModules."_L1) || attribute.startsWith("homeModules."_L1) || attribute.startsWith("homeManagerModules."_L1))
        attribute = attribute.section(u'.', 1);
    const QString project = key.section(u'/', 1, 1);
    return attribute == "default"_L1 ? project : project + u" · "_s + attribute;
}

QSet<QString> listKeys(const QJsonObject &list)
{
    QSet<QString> keys;
    for (const auto &[part, prefix] : { std::pair(u"nixpkgs"_s, u"nix:"_s), std::pair(u"flathub"_s, u"flathub:"_s), std::pair(u"flakes"_s, u"flake:"_s), std::pair(u"services"_s, u"service:"_s) })
        for (const QJsonValue &item : list[part].toArray())
            keys.insert(prefix + item.toString());
    return keys;
}

QStringList sorted(const QSet<QString> &set)
{
    QStringList list(set.begin(), set.end());
    list.sort(Qt::CaseInsensitive);
    return list;
}

// An address that is encrypted, or a public key.
bool validCache(const QString &text)
{
    static const QRegularExpression pattern(u"^(https://[A-Za-z0-9.-]+(:[0-9]+)?(/[A-Za-z0-9._/-]*)?|[A-Za-z0-9._-]+:[A-Za-z0-9+/]{43}=)$"_s);
    return pattern.match(text).hasMatch();
}

bool validBranch(const QString &text)
{
    static const QRegularExpression pattern(u"^[A-Za-z0-9_.-]{1,100}$"_s);
    return pattern.match(text).hasMatch();
}

} // namespace

bool Store::validKey(const QString &key)
{
    static const QRegularExpression nix(u"^nix:[A-Za-z0-9_][A-Za-z0-9_+'-]*(\\.[A-Za-z0-9_][A-Za-z0-9_+'-]*)?$"_s);
    static const QRegularExpression flathub(u"^flathub:[A-Za-z0-9_-]+(\\.[A-Za-z0-9_-]+){2,}$"_s);
    // Always one exact version: another computer gets the same one.
    static const QRegularExpression flake(u"^flake:(github|gitlab|codeberg):[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+/[0-9a-f]{40}(\\?dir=[A-Za-z0-9_-][A-Za-z0-9_.-]*(/[A-Za-z0-9_-][A-Za-z0-9_.-]*)*)?#[A-Za-z0-9_][A-Za-z0-9_+.-]*$"_s);
    static const QRegularExpression service(u"^service:[a-z0-9-]{1,40}$"_s);
    return service.match(key).hasMatch() || nix.match(key).hasMatch() || flathub.match(key).hasMatch() || flake.match(key).hasMatch();
}

Store::Store(const Setup &setup, const Channels *channels, QObject *parent)
    : QObject(parent)
    , m_setup(setup)
    , m_channels(channels)
    , m_lock(stateFolder() + u"/change.lock"_s)
    , m_copyLock(stateFolder() + u"/change.lock"_s)
{
    // Another choice, or a newer version to offer.
    if (channels)
        connect(channels, &Channels::changed, this, [this] {
            ++m_revision;
            emit changed();
        });
}

// A build that is still running is abandoned, the list goes back to its previous content.
Store::~Store()
{
    if (m_process && m_state == "building"_L1) {
        m_process->disconnect(this);
        ::kill(-m_process->processId(), SIGTERM);
        m_process->waitForFinished(3000);
        restoreFiles();
    }
    if (m_state == "password"_L1 && !m_checking)
        restoreFiles();
}

// The first thing of every change. With another application at work, nothing is touched and the changes keep waiting.
bool Store::begin()
{
    if (!m_lock.take() || !repair()) {
        m_lock.release();
        setState(u"failed"_s, u"elsewhere"_s);
        return false;
    }
    // The files of a backup still wait: a change built from the old ones would undo it.
    if (const QString source = QJsonDocument::fromJson(content(journal()))["source"_L1].toString(); !source.isEmpty()) {
        m_source = source;
        setState(u"failed"_s, u"half"_s);
        return false;
    }
    if (QSet<QString> keys; readList(keys))
        m_installed = keys;
    return true;
}

bool Store::hold()
{
    return m_copyLock.take();
}

void Store::letGo()
{
    m_copyLock.release();
    announce();
}

bool Store::occupied()
{
    if (m_lock.held())
        return false;
    const bool taken = (QFile::exists(journal()) && helperRuns()) || !m_lock.take();
    m_lock.release();
    return taken;
}

// Written in place: the watchers would lose a file that is replaced.
void Store::announce() const
{
    if (QFile file(lastChange()); file.open(QIODevice::WriteOnly))
        file.write(QByteArray::number(QCoreApplication::applicationPid()) + ' ' + QByteArray::number(QDateTime::currentMSecsSinceEpoch()));
}

void Store::recover()
{
    if (!QFile::exists(lastChange()))
        announce();
    m_watcher.addPath(lastChange());
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        const QByteArray author = content(lastChange()).split(' ').first();
        if (author.isEmpty() || author.toLongLong() == QCoreApplication::applicationPid())
            return;
        emit elsewhere();
    });
    // The journal of a change that still runs in another application is not a crash.
    mend();
    reload();
}

void Store::mend()
{
    if (busy() || !m_lock.take())
        return;
    if (!repair())
        QTimer::singleShot(2000, this, [this] {
            mend();
            reload();
        });
    m_lock.release();
}

// After a power cut or a crash, the files go back to the ones of the running system.
bool Store::repair()
{
    QFile file(journal());
    if (file.open(QIODevice::ReadOnly)) {
        if (helperRuns())
            return false;
        const QJsonObject data = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        const bool started = data.contains("system"_L1) && QFileInfo(systemProfile()).canonicalFilePath() == data["system"_L1].toString();
        // The system of a backup was started just before the interruption: its files follow.
        if (const QString source = data["source"_L1].toString(); !source.isEmpty() && m_setup.valid()) {
            const bool copied = !started || QProcess::execute(backupHelper(), { m_setup.flake, u"finish"_s, source, data["backups"_L1].toString() }) == 0;
            // A full disk, most often: it is tried again the next time, as long as there is something to copy.
            if (copied || !QFile::exists(source + u"/flake.nix"_s))
                QFile::remove(journal());
            return true;
        }
        const bool setup = data["setup"_L1].toBool();
        bool edited = false; // by the user since the interruption
        QList<Saved> saved;
        for (const QJsonValue &item : data["files"_L1].toArray()) {
            saved.append({ item["file"_L1].toString(), item["existed"_L1].toBool(),
                QByteArray::fromBase64(item["content"_L1].toString().toLatin1()) });
            if (const QString written = item["written"_L1].toString(); !written.isEmpty() && written != QLatin1StringView(hashOf(saved.last().path)) && content(saved.last().path) != saved.last().content)
                edited = true;
        }
        if (started || (m_setup.valid() && (setup || edited))) {
            // The new system was started just before the interruption: the files are right.
            QFile::remove(journal());
        } else if (setup || (m_setup.valid() && !saved.isEmpty() && (saved.first().path == m_setup.file || saved.first().path == lockFile() || saved.first().path == choicesFile()))) {
            m_saved = saved;
            restoreFiles();
        }
    }
    return true;
}

void Store::reload()
{
    if (!m_setup.valid())
        return;
    QSet<QString> keys;
    if (!readList(keys))
        setState(u"failed"_s, u"list"_s);
    m_installed = keys;
    readSystem();
    ++m_revision;
    emit changed();
}

// ---- List ---- //

bool Store::readList(QSet<QString> &keys) const
{
    QFile file(m_setup.file);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray content = file.readAll();
    const QJsonDocument document = QJsonDocument::fromJson(content);
    if (!document.isObject())
        return false;
    keys += listKeys(document.object());
    return true;
}

bool Store::writeList(const QSet<QString> &keys)
{
    QJsonArray nixpkgs;
    QJsonArray flathub;
    QJsonArray flakes;
    QJsonArray services;
    for (const QString &key : sorted(keys))
        (key.startsWith("nix:"_L1) ? nixpkgs : key.startsWith("flake:"_L1) ? flakes : key.startsWith("service:"_L1) ? services : flathub).append(key.section(u':', 1));

    if (!saveFiles({ m_setup.file }))
        return false;
    QJsonObject list = QJsonDocument::fromJson(m_saved.first().content).object();
    list[u"nixpkgs"_s] = nixpkgs;
    list[u"flathub"_s] = flathub;
    if (flakes.isEmpty())
        list.remove(u"flakes"_s);
    else
        list[u"flakes"_s] = flakes;
    if (services.isEmpty())
        list.remove(u"services"_s);
    else
        list[u"services"_s] = services;

    // An application without a channel here uses the nixpkgs of the configuration.
    if (const QJsonObject channels = wantedChannels(keys); channels.isEmpty())
        list.remove(u"channels"_s);
    else
        list[u"channels"_s] = channels;

    // A cache leaves with the last package of its flake.
    QJsonObject caches = list[u"caches"_s].toObject();
    for (auto it = m_caches.cbegin(); it != m_caches.cend(); ++it)
        caches[it.key()] = QJsonArray::fromStringList(it.value());
    for (const QString &project : caches.keys()) {
        const bool used = std::any_of(keys.begin(), keys.end(), [&](const QString &key) { return key.startsWith(u"flake:"_s + Forge::source(project) + u'/'); });
        if (!used || caches[project].toArray().isEmpty())
            caches.remove(project);
    }
    if (caches.isEmpty())
        list.remove(u"caches"_s);
    else
        list[u"caches"_s] = caches;

    // The commit is what is installed, the branch only says where its next version is.
    QJsonObject branches;
    const QVariantMap followed = this->branches();
    for (auto it = followed.cbegin(); it != followed.cend(); ++it)
        if (keys.contains(it.key()))
            branches[it.key().section(u':', 1)] = it.value().toString();
    if (branches.isEmpty())
        list.remove(u"branches"_s);
    else
        list[u"branches"_s] = branches;

    QJsonObject settings;
    for (const QString &key : keys)
        if (const QJsonArray wanted = m_settings.value(key, savedSettings()[key.section(u':', 1)].toArray()); !wanted.isEmpty())
            settings[key.section(u':', 1)] = wanted;
    if (settings.isEmpty())
        list.remove(u"settings"_s);
    else
        list[u"settings"_s] = settings;
    if (!writeFile(m_setup.file, QJsonDocument(list).toJson()))
        return false;
    declare(m_setup.file);
    return true;
}

QJsonArray Store::extra(const QString &part) const
{
    QFile file(m_setup.file);
    return m_setup.valid() && file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll())[part].toArray() : QJsonArray();
}

bool Store::setExtra(const QString &part, const QJsonArray &content)
{
    if (!m_setup.valid() || busy())
        return false;
    if ((QFile::exists(journal()) && helperRuns()) || !m_lock.take())
        return false;
    const auto done = qScopeGuard([this] { m_lock.release(); });
    QJsonObject list;
    QFile file(m_setup.file);
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly))
            return false;
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        if (!document.isObject())
            return false;
        list = document.object();
    }
    if (list[part].toArray() == content)
        return true;
    if (content.isEmpty())
        list.remove(part);
    else
        list[part] = content;
    if (!writeFile(m_setup.file, QJsonDocument(list).toJson()))
        return false;
    declare(m_setup.file);
    announce();
    return true;
}

// ---- Safety ---- //

// Remembers the files in memory and in the journal, before they are changed.
bool Store::saveFiles(const QStringList &paths)
{
    QList<Saved> saved;
    QJsonArray files;
    for (const QString &path : paths) {
        QFile file(path);
        Saved item { path, file.exists(), {} };
        if (item.existed) {
            if (!file.open(QIODevice::ReadOnly))
                return false;
            item.content = file.readAll();
        }
        saved.append(item);
        files.append(QJsonObject { { u"file"_s, path }, { u"existed"_s, item.existed },
            { u"content"_s, QString::fromLatin1(item.content.toBase64()) } });
    }
    if (!writeFile(journal(), QJsonDocument(QJsonObject { { u"setup"_s, m_settingUp }, { u"files"_s, files } }).toJson()))
        return false;
    m_saved = saved;
    return true;
}

// Adds to the journal what the change wrote, and the system that it starts: repair() reads them.
bool Store::note(const QString &system, bool written)
{
    QJsonObject data = QJsonDocument::fromJson(content(journal())).object();
    QJsonArray files = data["files"_L1].toArray();
    for (qsizetype i = 0; i < files.size(); ++i) {
        QJsonObject item = files[i].toObject();
        item["written"_L1] = written ? QString::fromLatin1(hashOf(item["file"_L1].toString())) : QString();
        files[i] = item;
    }
    data["files"_L1] = files;
    if (!system.isEmpty())
        data["system"_L1] = system;
    return files.isEmpty() || writeFile(journal(), QJsonDocument(data).toJson());
}

void Store::restoreFiles()
{
    if (m_saved.isEmpty())
        return;
    bool restored = true;
    for (const Saved &item : std::as_const(m_saved)) {
        if (item.existed) {
            restored = writeFile(item.path, item.content) && restored;
        } else if (QFile::exists(item.path)) {
            restored = QFile::remove(item.path) && restored;
            if (inGit(item.path))
                QProcess::execute(u"git"_s, { u"-C"_s, QFileInfo(item.path).path(), u"rm"_s, u"--cached"_s, u"-q"_s, u"-f"_s,
                    u"--ignore-unmatch"_s, u"--"_s, item.path });
        }
    }
    m_saved.clear();
    if (restored)
        QFile::remove(journal());
}

// A flake only sees the files that git knows.
void Store::declare(const QString &path) const
{
    if (inGit(path))
        QProcess::execute(u"git"_s, { u"-C"_s, QFileInfo(path).path(), u"add"_s, u"-N"_s, u"--"_s, path });
}

QString Store::copiesFolder()
{
    return stateFolder() + u"/before-setup"_s;
}

// The last 20 lists are kept in ~/.local/state/nihility-center/history. No page shows them: only a way out by hand.
void Store::saveHistory(const QByteArray &content) const
{
    QDir folder(stateFolder() + u"/history"_s);
    folder.mkpath(u"."_s);
    QFile file(folder.filePath(QDateTime::currentDateTime().toString(u"yyyy-MM-dd_HH-mm-ss"_s) + u".json"_s));
    if (file.open(QIODevice::WriteOnly))
        file.write(content);
    file.close();
    QStringList files = folder.entryList({ u"*.json"_s }, QDir::Files, QDir::Name);
    while (files.size() > 20)
        folder.remove(files.takeFirst());
}

QSet<QString> Store::formerKeys() const
{
    QSet<QString> keys;
    const QDir folder(stateFolder() + u"/history"_s);
    for (const QString &name : folder.entryList({ u"*.json"_s }, QDir::Files))
        if (QFile file(folder.filePath(name)); file.open(QIODevice::ReadOnly))
            keys += listKeys(QJsonDocument::fromJson(file.readAll()).object());
    return keys;
}

// What going back to a list would add, change or remove.
QVariantMap Store::difference(const QJsonObject &list, const QSet<QString> &current) const
{
    const QSet<QString> keys = listKeys(list);
    QStringList adds;
    QStringList changes;
    QStringList removes;
    QHash<QString, QString> leaving;
    for (const QString &key : sorted(current - keys))
        leaving.insert(application(key), key);
    for (const QString &key : sorted(keys - current))
        (leaving.remove(application(key)) ? changes : adds) << label(key);
    for (const QString &key : std::as_const(leaving))
        removes << label(key);
    removes.sort(Qt::CaseInsensitive);
    return { { u"adds"_s, adds }, { u"changes"_s, changes }, { u"removes"_s, removes },
        { u"settings"_s, list["settings"_L1].toObject() != savedSettings() } };
}

// ---- Backups ---- //

QString Store::backupHelper()
{
    return qEnvironmentVariable("NIHILITY_CENTER_BACKUP", u"nihility-center-backup"_s);
}

// The list has the same place in a copy of the configuration.
QString Store::listIn(const QString &folder) const
{
    return m_setup.file.startsWith(m_setup.flake + u'/') ? folder + m_setup.file.mid(m_setup.flake.size()) : m_setup.file;
}

QVariantMap Store::compare(const QString &backup) const
{
    QSet<QString> current;
    QFile file(listIn(backup));
    // A backup from before the first start has no list: every application would leave it.
    const QJsonObject list = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
    return readList(current) ? difference(list, current) : QVariantMap();
}

// The configuration only changes at the end, once the system of the backup runs. A failure has nothing to put back.
void Store::restoreBackup(const QString &backup, const QString &backups)
{
    if (!m_setup.valid() || m_process || busy() || pendingCount() > 0 || !begin())
        return;
    m_log.clear();
    m_painted.clear();
    m_lastLine.clear();
    m_skipped.clear();
    emit logChanged();
    m_backups = backups;
    m_source = stateFolder() + u"/restore"_s;
    setState(u"building"_s);
    startGroup(backupHelper(), { m_setup.flake, u"prepare"_s, backup, m_source }, [this](bool ok, const QString &) {
        if (ok)
            build();
        else
            finish(u"failed"_s, u"copy"_s);
    });
}

// ---- Sharing ---- //

bool Store::exportList(const QUrl &target, bool settings) const
{
    QFile file(m_setup.file);
    if (!m_setup.valid() || !target.isLocalFile() || !file.open(QIODevice::ReadOnly))
        return false;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject())
        return false;
    QJsonObject list = document.object();
    if (!settings) {
        // The boxes of the services hold nothing private.
        QJsonObject kept;
        for (const QJsonValue &id : list[u"services"_s].toArray())
            if (const QJsonValue boxes = list[u"settings"_s][id.toString()]; boxes.isArray())
                kept[id.toString()] = boxes;
        list[u"settings"_s] = kept;
    }
    // One that came from a file of this computer cannot be downloaded elsewhere.
    QJsonArray images;
    for (const QJsonValue &image : list[u"appimages"_s].toArray())
        if (image["file"_L1].toString().startsWith("https://"_L1))
            images.append(image);
    list[u"appimages"_s] = images;
    return writeFile(target.toLocalFile(), QJsonDocument(list).toJson());
}

QVariantMap Store::readShared(const QUrl &source) const
{
    QFile file(source.toLocalFile());
    const QVariantMap damaged { { u"problem"_s, u"shareDamaged"_s } };
    if (!source.isLocalFile() || !file.open(QIODevice::ReadOnly) || file.size() > (1 << 20))
        return damaged;
    const QJsonObject list = QJsonDocument::fromJson(file.readAll()).object();
    if (!list[u"nixpkgs"_s].isArray() && !list[u"flathub"_s].isArray() && !list[u"flakes"_s].isArray() && !list[u"services"_s].isArray())
        return damaged;

    QSet<QString> here;
    for (const QString &key : m_installed + m_add)
        here.insert(application(key));
    QVariantList entries;
    // Only one login screen can run, and the one of this computer stays.
    QFile sessions(m_setup.sessions);
    bool login = sessions.open(QIODevice::ReadOnly) && sessions.readAll().startsWith("login ");
    for (const QString &key : m_installed + m_add)
        login = login || (key.startsWith("service:"_L1) && Services::login(key.section(u':', 1)));
    for (const QString &key : sorted(listKeys(list))) {
        // The same flake in another version is an update, not something to add.
        if (!validKey(key) || here.contains(application(key)))
            continue;
        here.insert(application(key));
        // Turned on by the configuration: a second time could stop the build.
        if (m_setup.provided.contains(key))
            continue;
        const bool service = key.startsWith("service:"_L1);
        if (service && Services::login(key.section(u':', 1))) {
            if (login)
                continue;
            login = true;
        }
        if (!service && !key.startsWith("flake:"_L1)) {
            const bool flathub = key.startsWith("flathub:"_L1);
            entries << QVariantMap { { u"kind"_s, u"app"_s }, { u"key"_s, key }, { u"name"_s, key.section(u':', 1) },
                { u"problem"_s, flathub ? flathubProblem() : QString() } };
            continue;
        }
        const QString part = key.section(u':', 1);
        const QString attribute = key.section(u'#', 1);
        const bool system = attribute.startsWith("nixosModules."_L1);
        const bool personal = attribute.startsWith("homeModules."_L1) || attribute.startsWith("homeManagerModules."_L1);
        const QString problem = service ? (Services::known(part) && !m_setup.missing.contains(part) ? QString() : u"svUnknown"_s) : !system && !personal ? QString() : !m_setup.modules ? u"flakeModuleOld"_s : personal && !m_setup.home ? u"shareNoHome"_s : QString();
        entries << QVariantMap { { u"kind"_s, service ? u"service"_s : system ? u"module"_s : u"flake"_s }, { u"key"_s, key }, { u"name"_s, label(key) },
            { u"text"_s, service ? QString() : part.section(u'#', 0, 0) }, { u"branch"_s, list[u"branches"_s][part].toString() }, { u"problem"_s, problem } };
        // Settings can change any option of the system: each one is shown and they have their own box.
        const QJsonArray settings = list[u"settings"_s][part].toArray();
        QStringList lines;
        for (const QJsonValue &setting : settings) {
            const QByteArray value = QJsonDocument(QJsonArray { setting["value"_L1] }).toJson(QJsonDocument::Compact);
            const QByteArray path = QJsonDocument(QJsonArray { setting["path"_L1].toVariant().toStringList().join(u'.') }).toJson(QJsonDocument::Compact);
            lines << QString::fromUtf8(path.sliced(2).chopped(2)) + u" = "_s + QString::fromUtf8(value.sliced(1).chopped(1));
        }
        // Invisible characters could show another text than the real one.
        static const QRegularExpression invisible(u"\\p{Cf}"_s);
        lines.replaceInStrings(invisible, u"?"_s);
        if (!lines.isEmpty() && problem.isEmpty())
            entries << QVariantMap { { u"kind"_s, u"settings"_s }, { u"key"_s, key }, { u"name"_s, label(key) }, { u"text"_s, lines.join(u'\n') },
                { u"settings"_s, settings.toVariantList() } };
        const QString project = Forge::project(part.section(u'/', 0, 1));
        const QStringList caches = list[u"caches"_s][project].toVariant().toStringList();
        if (const QStringList fresh = newCaches(project, caches); !fresh.isEmpty() && problem.isEmpty())
            entries << QVariantMap { { u"kind"_s, u"cache"_s }, { u"key"_s, key }, { u"name"_s, label(key) }, { u"text"_s, fresh.join(u'\n') },
                { u"project"_s, project }, { u"caches"_s, fresh } };
    }
    for (const QJsonValue &image : list[u"appimages"_s].toArray())
        if (image["file"_L1].toString().startsWith("https://"_L1))
            entries << QVariantMap { { u"kind"_s, u"appimage"_s }, { u"key"_s, image["id"_L1].toString() }, { u"name"_s, image["name"_L1].toString() },
                { u"text"_s, image["file"_L1].toString() }, { u"entry"_s, image.toVariant() } };
    return { { u"entries"_s, entries } };
}

void Store::addShared(const QVariantList &entries)
{
    if (busy())
        return;
    QStringList keys;
    for (const QVariant &value : entries)
        if (const QVariantMap entry = value.toMap(); QStringList { u"app"_s, u"service"_s, u"flake"_s, u"module"_s }.contains(entry[u"kind"_s].toString()))
            if (const QString key = entry[u"key"_s].toString(); !keys.contains(key) && !m_installed.contains(key) && !m_add.contains(key))
                keys << key;
    for (const QVariant &value : entries) {
        const QVariantMap entry = value.toMap();
        const QString kind = entry[u"kind"_s].toString();
        const QString key = entry[u"key"_s].toString();
        if (!keys.contains(key))
            continue;
        if (kind == "settings"_L1) {
            useSettings(key, entry[u"settings"_s].toList());
        } else if (kind == "cache"_L1) {
            // The ones accepted before for this project stay.
            const QString project = entry[u"project"_s].toString();
            QStringList caches = m_caches.value(project, savedCaches(project));
            for (const QString &cache : entry[u"caches"_s].toStringList())
                if (!caches.contains(cache))
                    caches << cache;
            useCaches(project, caches);
        } else if (kind != "app"_L1 && kind != "service"_L1) {
            useBranch(key, entry[u"branch"_s].toString());
        }
    }
    toggleAll(keys);
}

QStringList Store::savedCaches(const QString &project) const
{
    QFile file(m_setup.file);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll())["caches"_L1][project].toVariant().toStringList() : QStringList();
}

// ---- System ---- //

// What the rest of the configuration already installs, read from the running system.
void Store::readSystem()
{
    QStringList profiles;
    for (const QString &path : { u"/run/current-system/sw"_s, u"/etc/profiles/per-user/"_s + qEnvironmentVariable("USER") })
        if (const QString real = QFileInfo(path).canonicalFilePath(); !real.isEmpty())
            profiles << real;

    readProfiles(profiles, {});

    auto *flatpak = new QProcess(this);
    connect(flatpak, &QProcess::finished, this, [this, flatpak] {
        const QStringList ids = QString::fromUtf8(flatpak->readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts);
        m_systemFlatpaks = QSet<QString>(ids.begin(), ids.end());
        flatpak->deleteLater();
        ++m_revision;
        emit changed();
    });
    connect(flatpak, &QProcess::errorOccurred, flatpak, &QObject::deleteLater);
    flatpak->start(u"flatpak"_s, { u"list"_s, u"--app"_s, u"--columns=application"_s });
}

// Home Manager puts its packages in a profile inside the profile, so it is opened too.
void Store::readProfiles(const QStringList &profiles, const QSet<QString> &known)
{
    auto *nix = new QProcess(this);
    connect(nix, &QProcess::finished, this, [this, nix, known] {
        const QStringList lines = QString::fromUtf8(nix->readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts);
        nix->deleteLater();
        const QSet<QString> paths = known + QSet<QString>(lines.begin(), lines.end());
        const QStringList nested = lines.filter(QRegularExpression(u"-home-manager-path$"_s));
        if (!nested.isEmpty()) {
            readProfiles(nested, paths);
            return;
        }
        m_systemPaths = paths;
        m_systemPackages.clear();
        for (const QString &path : paths)
            m_systemPackages.insert(packageName(path));
        ++m_revision;
        emit changed();
    });
    nix->start(u"nix-store"_s, QStringList { u"-q"_s, u"--references"_s } + profiles);
}

// "firefox" for "/nix/store/...-firefox-140.0"
QString Store::packageName(const QString &path)
{
    static const QRegularExpression version(u"-[0-9].*$"_s);
    return path.section(u'/', 3).mid(33).remove(version).toLower();
}

QStringList Store::packages(const QStringList &names) const
{
    QStringList found;
    for (const QString &path : m_systemPaths)
        if (names.contains(packageName(path), Qt::CaseInsensitive))
            found << path;
    return found;
}

// What starts an installed application, empty when it has no window.
QStringList Store::line(const QString &key, const QString &packageName) const
{
    const QString name = key.section(u':', 1);
    if (key.startsWith("nix:"_L1))
        return packageName.isEmpty() ? QStringList() : Trial::command(packages({ packageName }));
    if (key.startsWith("flake:"_L1)) {
        const QString package = picture(key)[u"package"_s].toString();
        return package.isEmpty() ? QStringList() : Trial::command({ package });
    }
    const QString flatpak = QStandardPaths::findExecutable(u"flatpak"_s);
    if (!key.startsWith("flathub:"_L1) || flatpak.isEmpty() || !m_systemFlatpaks.contains(name)
        || QStandardPaths::locate(QStandardPaths::ApplicationsLocation, name + u".desktop"_s).isEmpty())
        return {};
    return { flatpak, u"run"_s, name };
}

bool Store::open(const QString &key, const QString &packageName) const
{
    return launchLine(line(key, packageName));
}

// ---- Changes ---- //

QString Store::status(const QString &key, const QString &packageName) const
{
    if (m_add.contains(key))
        return u"adding"_s;
    if (m_remove.contains(key))
        return u"removing"_s;
    if (m_installed.contains(key))
        return u"installed"_s;
    const bool present = key.startsWith("service:"_L1) ? m_setup.provided.contains(key) : key.startsWith("nix:"_L1)
        ? m_setup.provided.contains(key.section(u':', 1))
            || (!packageName.isEmpty() && m_systemPackages.contains(packageName.toLower()))
        : m_systemFlatpaks.contains(key.section(u':', 1));
    return present ? u"system"_s : QString();
}

bool Store::canTakeOver(const QString &key, const QString &path) const
{
    return key.startsWith("nix:"_L1) && m_systemPaths.contains(path) && !m_setup.provided.contains(key.section(u':', 1));
}

// Why Flathub is blocked, empty when it works.
QString Store::flathubProblem() const
{
    if (m_setup.flathubReady())
        return {};
    return m_setup.flathub == "no-flatpak"_L1 ? u"no-flatpak"_s : u"no-nix-flatpak"_s;
}

QStringList Store::managed() const
{
    return sorted(m_installed + m_add).filter(QRegularExpression(u"^(?!flake:|service:)"_s));
}

QStringList Store::flakes() const
{
    return sorted(m_installed + m_add).filter(QRegularExpression(u"^flake:"_s));
}

QVariantList Store::pending() const
{
    QVariantList list;
    for (const QString &key : sorted(m_add))
        list << QVariantMap { { u"key"_s, key }, { u"adding"_s, true } };
    for (const QString &key : sorted(m_remove))
        list << QVariantMap { { u"key"_s, key }, { u"adding"_s, false } };
    for (const QString &key : changedSettings())
        list << QVariantMap { { u"key"_s, key }, { u"adding"_s, false }, { u"changed"_s, true } };
    for (const QString &key : movedKeys())
        list << QVariantMap { { u"key"_s, key }, { u"adding"_s, false }, { u"changed"_s, true } };
    for (const QString &channel : sorted(m_refresh))
        list << QVariantMap { { u"key"_s, u"channel:"_s + channel }, { u"adding"_s, false }, { u"changed"_s, true } };
    return list;
}

void Store::toggleAll(const QStringList &keys)
{
    if (busy())
        return;
    for (const QString &key : keys) {
        // Without Flatpak an application can only leave the list.
        if (!validKey(key) || (key.startsWith("flathub:"_L1) && !m_setup.flathubReady() && !m_installed.contains(key)))
            continue;
        m_sources.remove(key);
        if (!m_add.remove(key) && !m_remove.remove(key)) {
            (m_installed.contains(key) ? m_remove : m_add).insert(key);
            // The choice of now: changing the channel afterwards does not touch it.
            if (m_add.contains(key) && key.startsWith("nix:"_L1) && m_channels && !followsSystem(key))
                m_sources[key] = m_channels->source();
        }
    }
    ++m_revision;
    emit changed();
}

// ---- Channels ---- //

QJsonObject Store::savedChannels() const
{
    QFile file(m_setup.file);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll())["channels"_L1].toObject() : QJsonObject();
}

QString Store::channel(const QString &key) const
{
    return m_sources.contains(key) ? m_sources.value(key) : savedChannel(key);
}

QString Store::savedChannel(const QString &key) const
{
    const QJsonObject saved = savedChannels();
    for (auto it = saved.begin(); it != saved.end(); ++it)
        if (it.value()["apps"_L1].toArray().contains(key.section(u':', 1)))
            return it.key();
    return {};
}

QString Store::channelName(const QString &key) const
{
    const QString source = channel(key);
    if (!m_channels)
        return {};
    if (source.isEmpty())
        return m_channels->configuration();
    const QString saved = savedChannels()[source]["name"_L1].toString();
    return saved.isEmpty() || m_sources.contains(key) ? m_channels->pin(source).name : saved;
}

// Of the applications that are already there and stay.
QStringList Store::movedKeys() const
{
    QStringList keys;
    for (auto it = m_sources.cbegin(); it != m_sources.cend(); ++it)
        if (m_installed.contains(it.key()) && !m_remove.contains(it.key()))
            keys << it.key();
    keys.sort(Qt::CaseInsensitive);
    return keys;
}

void Store::useChannel(const QStringList &keys, const QString &channel)
{
    if (busy() || !m_channels || !m_channels->available().contains(channel))
        return;
    const QString source = m_channels->from(channel);
    for (const QString &key : keys) {
        if (!key.startsWith("nix:"_L1) || followsSystem(key) || m_remove.contains(key))
            continue;
        if (m_add.contains(key))
            m_sources[key] = source;
        else if (m_installed.contains(key) && savedChannel(key) != source)
            m_sources[key] = source;
        else
            m_sources.remove(key);
    }
    ++m_revision;
    emit changed();
}

QStringList Store::oldChannels() const
{
    QStringList old;
    const QJsonObject saved = savedChannels();
    for (auto it = saved.begin(); it != saved.end(); ++it)
        if (const Channels::Pin pin = m_channels ? m_channels->pin(it.key()) : Channels::Pin(); pin.valid() && pin.commit != it.value()["commit"_L1].toString())
            old << it.key();
    return old;
}

void Store::updateChannels()
{
    if (busy())
        return;
    const QStringList old = oldChannels();
    m_refresh = QSet<QString>(old.begin(), old.end());
    ++m_revision;
    emit changed();
}

// All the applications of a channel share one exact version. It only moves when something new comes from it, or when asked.
QJsonObject Store::wantedChannels(const QSet<QString> &keys) const
{
    QJsonObject channels;
    const QJsonObject saved = savedChannels();
    for (const QString &source : { u"stable"_s, u"unstable"_s }) {
        QJsonArray apps;
        bool fresh = m_refresh.contains(source);
        for (const QString &key : sorted(keys))
            if (key.startsWith("nix:"_L1) && channel(key) == source) {
                apps.append(key.section(u':', 1));
                fresh = fresh || m_sources.contains(key);
            }
        if (apps.isEmpty())
            continue;
        const Channels::Pin pin = m_channels ? m_channels->pin(source) : Channels::Pin();
        QJsonObject channel = saved[source].toObject();
        if (fresh && pin.valid())
            channel = { { u"name"_s, pin.name }, { u"commit"_s, pin.commit } };
        channel[u"apps"_s] = apps;
        channels[source] = channel;
    }
    return channels;
}

// What the user has not accepted yet, empty when there is nothing to ask.
QStringList Store::newCaches(const QString &project, const QStringList &caches) const
{
    QStringList known = m_setup.caches + m_caches.value(project);
    known += savedCaches(project);
    QStringList fresh;
    for (const QString &item : caches)
        if (validCache(item) && !known.contains(item) && !known.contains(item + u'/'))
            fresh << item;
    // An address is useless without its key.
    const bool complete = !caches.filter(QRegularExpression(u"^https://"_s)).isEmpty() && !caches.filter(QRegularExpression(u"=$"_s)).isEmpty();
    return complete ? fresh : QStringList();
}

QVariantMap Store::branches() const
{
    QVariantMap branches;
    QFile file(m_setup.file);
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonObject saved = QJsonDocument::fromJson(file.readAll())["branches"_L1].toObject();
        for (auto it = saved.begin(); it != saved.end(); ++it)
            if (validBranch(it.value().toString()))
                branches[u"flake:"_s + it.key()] = it.value().toString();
    }
    for (auto it = m_branches.cbegin(); it != m_branches.cend(); ++it)
        branches[it.key()] = it.value();
    branches.removeIf([](const auto &one) { return one.value().toString().isEmpty(); });
    return branches;
}

void Store::useBranch(const QString &key, const QString &branch)
{
    if (!busy() && validKey(key) && (branch.isEmpty() || validBranch(branch)))
        m_branches[key] = branch;
}

QJsonObject Store::savedSettings() const
{
    QFile file(m_setup.file);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll())["settings"_L1].toObject() : QJsonObject();
}

QVariantList Store::settings(const QString &key) const
{
    return m_settings.value(key, savedSettings()[key.section(u':', 1)].toArray()).toVariantList();
}

// Read each time: a rebuild changes it while the window is open.
QVariantList Store::services(const QString &key) const
{
    QFile file(m_setup.services);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object()[key.section(u':', 1)].toArray().toVariantList();
}

QVariantMap Store::picture(const QString &key) const
{
    QFile file(m_setup.icons);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QVariantMap found = QJsonDocument::fromJson(file.readAll()).object()[key.section(u':', 1)].toObject().toVariantMap();
    if (const QString icon = found[u"icon"_s].toString(); !icon.isEmpty())
        found[u"icon"_s] = QUrl::fromLocalFile(icon).toString();
    return found;
}

// Of the flakes that are already there and stay.
QStringList Store::changedSettings() const
{
    QStringList keys;
    if (m_settings.isEmpty())
        return keys;
    const QJsonObject saved = savedSettings();
    for (auto it = m_settings.cbegin(); it != m_settings.cend(); ++it)
        if (m_installed.contains(it.key()) && !m_remove.contains(it.key()) && saved[it.key().section(u':', 1)].toArray() != it.value())
            keys << it.key();
    return keys;
}

void Store::useSettings(const QString &key, const QVariantList &settings)
{
    if (busy() || !validKey(key))
        return;
    QJsonArray valid;
    for (const QVariant &item : settings) {
        const QStringList path = item.toMap()[u"path"_s].toStringList();
        const QJsonValue value = QJsonValue::fromVariant(item.toMap()[u"value"_s]);
        if (!path.isEmpty() && !path.contains(QString()) && !value.isNull() && !value.isUndefined() && !value.isObject())
            valid.append(QJsonObject { { u"path"_s, QJsonArray::fromStringList(path) }, { u"value"_s, value } });
    }
    m_settings[key] = valid;
    ++m_revision;
    emit changed();
}

void Store::useCaches(const QString &project, const QStringList &caches)
{
    if (busy())
        return;
    QStringList valid;
    for (const QString &item : caches)
        if (validCache(item))
            valid << item;
    m_caches[project] = valid;
}

void Store::clearPending()
{
    m_caches.clear();
    m_branches.clear();
    m_settings.clear();
    m_sources.clear();
    m_refresh.clear();
    m_add.clear();
    m_remove.clear();
    ++m_revision;
    emit changed();
}

// ---- Rebuild ---- //

// The list is written, the system is built, and only then replaced. A failure puts the list back.
void Store::apply()
{
    if (!m_setup.valid() || pendingCount() == 0 || m_process || busy())
        return;
    m_source.clear();
    m_task.clear();
    m_log.clear();
    m_painted.clear();
    m_lastLine.clear();
    m_skipped.clear();
    emit logChanged();
    if (!begin())
        return;

    // Read again: someone may have edited the file since.
    QSet<QString> keys;
    if (!readList(keys)) {
        setState(u"failed"_s, u"list"_s);
        return;
    }
    keys += m_add;
    keys -= m_remove;
    if (!writeList(keys)) {
        restoreFiles();
        setState(u"failed"_s, u"write"_s);
        return;
    }
    build();
}

void Store::rebuild()
{
    if (!m_setup.valid() || m_process || m_state != "idle"_L1 || pendingCount() > 0 || !begin())
        return;
    m_log.clear();
    m_painted.clear();
    m_lastLine.clear();
    m_skipped.clear();
    m_freed.clear();
    m_task = u"rebuild"_s;
    emit logChanged();
    build();
}

// ---- First Start ---- //

void Store::install(const Setup &setup, const QList<std::pair<QString, QByteArray>> &files)
{
    if (m_process || busy() || m_setup.valid() || !begin())
        return;
    m_log.clear();
    m_painted.clear();
    m_lastLine.clear();
    emit logChanged();
    m_settingUp = true;
    m_setup = setup;

    // Nix adds the store to flake.lock during the build, so it is saved too.
    QStringList paths { setup.flake + u"/flake.lock"_s };
    for (const auto &[path, content] : files)
        paths << path;
    bool written = saveFiles(paths);
    const QString copies = copiesFolder() + u'/' + QDateTime::currentDateTime().toString(u"yyyy-MM-dd_HH-mm-ss"_s);
    written = written && QDir().mkpath(copies);
    for (const Saved &item : std::as_const(m_saved))
        if (written && item.existed)
            written = writeFile(copies + u'/' + QFileInfo(item.path).fileName(), item.content);
    for (const auto &[path, content] : files) {
        written = written && writeFile(path, content);
        if (written)
            declare(path);
    }
    if (written)
        build();
    else
        finish(u"failed"_s, u"write"_s);
}

// Something that a cancel can stop. "done" is not called after a cancel.
void Store::startGroup(const QString &program, const QStringList &arguments, const std::function<void(bool, const QString &)> &done)
{
    m_process = new QProcess(this);
    // Its own group, so that a cancel also stops what it started.
    m_process->setChildProcessModifier([] { ::setpgid(0, 0); });
    connect(m_process, &QProcess::readyReadStandardError, this, [this] {
        const QByteArray data = m_process->readAllStandardError();
        if (!updating()) {
            appendLog(data);
            return;
        }
        if (const QByteArray text = m_nix.read(data); !text.isEmpty())
            appendLog(text);
        setProgress(m_nix.progress());
    });
    connect(m_process, &QProcess::finished, this, [this, done](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(m_process->readAllStandardOutput()).trimmed();
        m_process->deleteLater();
        m_process = nullptr;
        if (m_state == "building"_L1)
            done(status == QProcess::NormalExit && code == 0, output);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_process->deleteLater();
        m_process = nullptr;
        done(false, {});
    });
    m_process->start(program, arguments);
}

void Store::build()
{
    // Where each try starts, for src/nixerror.h.
    appendLog("nihility-center: building\n");
    note();
    setState(u"building"_s);
    const QString flake = m_source.isEmpty() ? m_setup.flake : m_source;
    QStringList arguments { u"--extra-experimental-features"_s, u"nix-command flakes"_s, u"build"_s, u"--no-link"_s,
        u"--print-out-paths"_s, u"--print-build-logs"_s,
        flake + u"#nixosConfigurations.\""_s + m_setup.host + u"\".config.system.build.toplevel"_s };
    if (updating())
        arguments << u"--log-format"_s << u"internal-json"_s;
    // The running system does not know a new cache yet. Nix ignores this for the users it does not trust.
    QStringList caches;
    QFile file(listIn(flake));
    if (file.open(QIODevice::ReadOnly))
        for (const QJsonValue &item : QJsonDocument::fromJson(file.readAll())["caches"_L1].toObject())
            caches += item.toVariant().toStringList();
    caches.removeIf([](const QString &item) { return !validCache(item); });
    if (!caches.isEmpty())
        arguments << u"--option"_s << u"extra-substituters"_s << caches.filter(QRegularExpression(u"^https://"_s)).join(u' ')
                  << u"--option"_s << u"extra-trusted-public-keys"_s << caches.filter(QRegularExpression(u"=$"_s)).join(u' ');
    startGroup(u"nix"_s, arguments, [this](bool ok, const QString &system) {
        built(ok && system.startsWith("/nix/store/"_L1) ? system : QString());
    });
}

void Store::built(const QString &system)
{
    if (updating() && !system.isEmpty()) {
        QVariantMap progress = m_progress;
        progress[u"percent"_s] = 100;
        setProgress(progress);
    }
    if (m_trial) {
        if (!system.isEmpty()) {
            m_good = m_tried;
            m_goodSystem = system;
        } else if (!m_current.second.isEmpty()) {
            m_skipped << label(m_current.second);
        } else {
            // The other changes fail alone: the updates are not the problem.
            finish(u"failed"_s, u"build"_s);
            return;
        }
        nextTrial();
    } else if (system.isEmpty() && m_task == "update"_L1 && !m_newestKernel && kernelDate(content(lockFile())) > 0) {
        updateKernel();
    } else if (system.isEmpty()) {
        if (m_settingUp || !startTrials())
            finish(u"failed"_s, u"build"_s);
    } else {
        // The new lines can be in a part of the configuration that this computer does not use.
        QFile config(system + u"/etc/nihility-center/config.json"_s);
        const bool found = !m_settingUp || (config.open(QIODevice::ReadOnly)
            && QJsonDocument::fromJson(config.readAll())["flake"_L1].toString() == m_setup.flake);
        if (found)
            activate(system);
        else
            finish(u"failed"_s, u"unused"_s);
    }
}

QList<std::pair<QString, QString>> Store::pendingUpdates() const
{
    QList<std::pair<QString, QString>> updates;
    for (const QString &added : sorted(m_add))
        for (const QString &removed : sorted(m_remove))
            if (added.startsWith("flake:"_L1) && application(added) == application(removed)) {
                updates.append({ removed, added });
                break;
            }
    return updates;
}

// An update that cannot be built must not hold back the others: they are added one by one.
bool Store::startTrials()
{
    const auto updates = pendingUpdates();
    const bool others = pendingCount() > 2 * updates.size();
    if (updates.isEmpty() || (updates.size() == 1 && !others))
        return false;
    restoreFiles();
    QSet<QString> keys;
    if (!readList(keys))
        return false;
    keys += m_add;
    keys -= m_remove;
    for (const auto &[old, next] : updates) {
        keys.remove(next);
        keys.insert(old);
    }
    m_trial = true;
    m_queue = updates;
    m_good = keys;
    m_goodSystem.clear();
    m_current = {};
    if (!others) {
        nextTrial();
        return true;
    }
    m_tried = keys;
    if (writeList(m_tried))
        build();
    else
        finish(u"failed"_s, u"write"_s);
    return true;
}

void Store::nextTrial()
{
    restoreFiles();
    const bool last = m_queue.isEmpty();
    if (!last) {
        m_current = m_queue.takeFirst();
        m_tried = m_good;
        m_tried.remove(m_current.first);
        m_tried.insert(m_current.second);
    } else if (m_goodSystem.isEmpty()) {
        finish(u"failed"_s, u"build"_s);
        return;
    }
    if (!writeList(last ? m_good : m_tried))
        finish(u"failed"_s, u"write"_s);
    else if (last)
        activate(m_goodSystem);
    else
        build();
}

// ---- NihilityOS ---- //

bool Store::startUpdate(const QString &task)
{
    if (!m_setup.valid() || m_process || m_state != "idle"_L1 || pendingCount() > 0)
        return false;
    m_log.clear();
    m_painted.clear();
    m_lastLine.clear();
    m_skipped.clear();
    m_nix.clear();
    m_newestKernel = false;
    m_task = task;
    setProgress(m_nix.progress());
    emit logChanged();
    if (!begin())
        return false;
    // The list first: it goes in the history when it changes.
    QStringList files { lockFile() };
    if (task == "goback"_L1)
        files = { m_setup.file, lockFile() };
    if (task == "shell"_L1 || task == "steam"_L1)
        files = { choicesFile() };
    else if (task == "goback"_L1 && !shell().isEmpty())
        files << choicesFile();
    if (saveFiles(files))
        return true;
    finish(u"failed"_s, u"write"_s);
    return false;
}

void Store::updateSystem()
{
    if (!startUpdate(u"update"_s))
        return;
    setState(u"building"_s);
    startGroup(u"nix"_s, { u"--extra-experimental-features"_s, u"nix-command flakes"_s, u"flake"_s, u"update"_s, u"nihilityos"_s, u"--flake"_s, m_setup.flake },
        [this](bool ok, const QString &) {
            if (!ok)
                finish(u"failed"_s, u"download"_s);
            // This computer can already have a newer kernel than NihilityOS: it does not go back.
            else if (const qint64 date = kernelDate(content(lockFile())); date > 0 && date < kernelDate(m_saved.first().content))
                updateKernel();
            else
                build();
        });
}

QString Store::shell() const
{
    if (!m_setup.valid() || QStandardPaths::findExecutable(shellHelper()).isEmpty())
        return {};
    static const QRegularExpression line(u"^\\s*shell\\s*=\\s*\"(dms|noctalia)\"\\s*;"_s, QRegularExpression::MultilineOption);
    return line.match(QString::fromUtf8(content(choicesFile()))).captured(1);
}

void Store::changeShell(const QString &shell)
{
    if (const QString now = this->shell(); now.isEmpty() || shell == now || (shell != "dms"_L1 && shell != "noctalia"_L1) || !startUpdate(u"shell"_s))
        return;
    setState(u"building"_s);
    startGroup(shellHelper(), { shell, m_setup.flake }, [this](bool ok, const QString &) {
        if (ok)
            build();
        else
            finish(u"failed"_s, u"write"_s);
    });
}

static const QRegularExpression &steamLine()
{
    static const QRegularExpression line(u"^(\\s*steamScale\\s*=\\s*\")([0-9.]*)(\"\\s*;)"_s, QRegularExpression::MultilineOption);
    return line;
}

QString Store::steamSize() const
{
    if (!m_setup.valid() || QStandardPaths::findExecutable(u"steam"_s).isEmpty())
        return {};
    const QRegularExpressionMatch found = steamLine().match(QString::fromUtf8(content(choicesFile())));
    // "1" comes from the first installer: nobody chose it, and NihilityOS follows the screen with it too.
    return !found.hasMatch() ? QString() : found.captured(2).isEmpty() || found.captured(2) == "1"_L1 ? u"auto"_s : found.captured(2);
}

void Store::changeSteamSize(const QString &size)
{
    static const QRegularExpression number(u"^(auto|[1-4](\\.[0-9]{1,2})?)$"_s);
    if (const QString now = steamSize(); now.isEmpty() || size == now || !number.match(size).hasMatch() || !startUpdate(u"steam"_s))
        return;
    QString text = QString::fromUtf8(content(choicesFile()));
    const QRegularExpressionMatch found = steamLine().match(text);
    text.replace(found.capturedStart(2), found.capturedLength(2), size == "auto"_L1 ? QString() : size);
    if (!found.hasMatch() || !writeFile(choicesFile(), text.toUtf8())) {
        finish(u"failed"_s, u"write"_s);
        return;
    }
    build();
}

// An old CachyOS kernel can leave the internet: the one of NihilityOS can be gone.
void Store::updateKernel()
{
    m_newestKernel = true;
    m_nix.clear();
    setProgress(m_nix.progress());
    appendLog("nihility-center: taking the newest kernel\n");
    note({}, false); // Nix writes the file again
    const QByteArray before = content(lockFile());
    startGroup(u"nix"_s, { u"--extra-experimental-features"_s, u"nix-command flakes"_s, u"flake"_s, u"update"_s, u"nihilityos/nix-cachyos-kernel"_s, u"--flake"_s, m_setup.flake },
        [this, before](bool ok, const QString &) {
            if (!ok)
                finish(u"failed"_s, u"download"_s);
            // It already was the newest: a second build would fail like the first.
            else if (content(lockFile()) == before)
                finish(u"failed"_s, u"build"_s);
            else
                build();
        });
}

// Nothing is built: the system is still there. The files are written first, so the next change starts from this version.
void Store::goBack(int generation)
{
    const QString system = QFileInfo(systemProfile() + u'-' + QString::number(generation) + u"-link"_s).canonicalFilePath();
    if (system.isEmpty() || !startUpdate(u"goback"_s))
        return;
    const QString kept = system + u"/etc/nihility-center/"_s;
    // An older generation does not hold them: only the system goes back.
    if (const QByteArray lock = content(kept + u"flake.lock"_s); !lock.isEmpty()) {
        const QByteArray list = content(kept + u"list.json"_s);
        if (!writeFile(lockFile(), lock) || (!list.isEmpty() && !writeFile(m_setup.file, list))) {
            finish(u"failed"_s, u"write"_s);
            return;
        }
    }
    // Its shell too, or the next change would bring the other one back.
    const QString before = QString::fromUtf8(content(system + u"/etc/nihilityos/shell"_s)).trimmed();
    if (const QString now = shell(); !before.isEmpty() && !now.isEmpty() && before != now
        && QProcess::execute(shellHelper(), { before, m_setup.flake }) != 0) {
        finish(u"failed"_s, u"write"_s);
        return;
    }
    if (const QString lost = lostWith(system); !lost.isEmpty())
        finish(u"failed"_s, u"no-"_s + lost);
    else if (!note(system))
        finish(u"failed"_s, u"write"_s);
    else
        runAsRoot({ helper(), system, QString::number(generation) });
}

void Store::setProgress(const QVariantMap &progress)
{
    if (m_progress == progress)
        return;
    m_progress = progress;
    emit progressChanged();
}

// ---- Nix store ---- //

void Store::clean(const QStringList &generations)
{
    look(u"clean"_s, generations);
}

void Store::keep(int limit, const QStringList &generations)
{
    look(u"keep"_s, QStringList { u"--keep"_s, limit > 0 ? QString::number(limit) : u"all"_s } + generations);
}

void Store::optimise()
{
    look(u"optimise"_s, { u"--optimise"_s });
}

void Store::readCompression()
{
    look(u"compression"_s, { u"--compression"_s });
}

// The rest works without a password and can be cancelled. Deleting a version of the system cannot.
void Store::look(const QString &task, const QStringList &arguments)
{
    if (m_process || m_state != "idle"_L1 || pendingCount() > 0 || !begin())
        return;
    m_log.clear();
    m_painted.clear();
    m_lastLine.clear();
    m_skipped.clear();
    m_freed.clear();
    emit logChanged();
    m_task = task;
    const QString program = qEnvironmentVariable("NIHILITY_CENTER_CLEAN", u"nihility-center-clean"_s);
    if (task == "compression"_L1 || task == "keep"_L1 || (task == "clean"_L1 && !arguments.isEmpty())) {
        runAsRoot(QStringList { program } + arguments);
        return;
    }
    setState(u"building"_s);
    startGroup(program, arguments, [this](bool ok, const QString &output) {
        appendLog(output.toUtf8() + '\n');
        looked(ok ? 0 : 3);
    });
}

void Store::looked(int code)
{
    static const QRegularExpression pattern(u"([\\d.]+ [KMGT]?i?B) freed"_s);
    for (const QRegularExpressionMatch &match : pattern.globalMatch(m_log))
        m_freed = match.captured(1);
    finish(code == 0 ? u"done"_s : u"failed"_s, code == 0 ? QString() : code == 3 ? u"half"_s : u"activation"_s);
}

// ---- Password ---- //

bool Store::busy() const
{
    return m_state == "building"_L1 || m_state == "cancelling"_L1 || m_state == "activating"_L1 || m_state == "password"_L1;
}

// pkexec opens the password window of the desktop, then nihility-center-activate switches to the new system.
// "desktop" or "login" when the system of now has one and this one has none: the next start would be a black screen.
// Whatever removed it: a button, a flake, or the configuration.
QString Store::lostWith(const QString &system) const
{
    QFile now(m_setup.sessions);
    QFile next(system + u"/etc/nihility-center/sessions"_s);
    // An older system does not say what it has.
    if (!now.open(QIODevice::ReadOnly) || !next.open(QIODevice::ReadOnly))
        return {};
    const QByteArray before = '\n' + now.readAll();
    const QByteArray after = '\n' + next.readAll();
    for (const char *kind : { "desktop", "login" })
        if (const QByteArray line = '\n' + QByteArray(kind) + ' '; before.contains(line) && !after.contains(line))
            return QString::fromLatin1(kind);
    return {};
}

void Store::activate(const QString &system)
{
    if (const QString lost = lostWith(system); !lost.isEmpty()) {
        finish(u"failed"_s, u"no-"_s + lost);
        return;
    }
    if (restoring()
        && !writeFile(journal(), QJsonDocument(QJsonObject { { u"source"_s, m_source }, { u"backups"_s, m_backups }, { u"system"_s, system } }).toJson())) {
        finish(u"failed"_s, u"copy"_s);
        return;
    }
    if (!restoring() && !note(system)) {
        finish(u"failed"_s, u"write"_s);
        return;
    }
    runAsRoot({ helper(), system });
}

void Store::runAsRoot(const QStringList &command)
{
    m_command = command;
    m_asking = true;
    setState(u"activating"_s);
    startHelper(qEnvironmentVariable("NIHILITY_CENTER_PKEXEC", u"pkexec"_s), QStringList { u"--disable-internal-agent"_s } + command,
        [this](int code) {
            m_asking = false;
            // Refused by the user or by the rules: the answer is no. Any other 127 means that pkexec could not ask.
            if (m_state == "cancelling"_L1)
                finish(u"idle"_s);
            else if (code == 126 || (code == 127 && m_answer.contains("Not authorized")))
                finish(u"failed"_s, u"password"_s);
            else if (code == 127)
                askPassword();
            else
                finishActivation(code);
        });
}

void Store::askPassword()
{
    if (QStandardPaths::findExecutable(sudo()).isEmpty()) {
        finish(u"failed"_s, u"no-sudo"_s);
        return;
    }
    m_checking = false;
    m_wrongPassword = false;
    setState(u"password"_s);
}

// The password only goes to sudo, through a pipe. It is never written in a file, in the log or in a command.
void Store::submitPassword(const QString &password)
{
    if (m_state != "password"_L1 || m_checking || m_process || password.isEmpty())
        return;
    m_checking = true;
    m_wrongPassword = false;
    emit stateChanged();

    QProcess *process = startHelper(sudo(), QStringList { u"-S"_s, u"-k"_s, u"-p"_s, QString() } + m_command, [this](int code) {
        const bool refused = m_checking && code != 0;
        m_checking = false;
        if (!refused) {
            finishActivation(code);
        } else if (m_answer.contains("sudoers") || m_answer.contains("not allowed") || m_answer.contains("may not run")) {
            finish(u"failed"_s, u"not-admin"_s);
        } else {
            m_wrongPassword = true;
            emit stateChanged();
        }
    });
    QByteArray line = password.toUtf8() + '\n';
    process->write(line);
    process->closeWriteChannel();
    line.fill('\0');
}

QProcess *Store::startHelper(const QString &program, const QStringList &arguments, const std::function<void(int)> &done)
{
    m_answer.clear();
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    // The answers are compared, so they must be in English.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"LC_ALL"_s, u"C"_s);
    m_process->setProcessEnvironment(environment);
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const QByteArray data = m_process->readAllStandardOutput();
        m_answer += data;
        appendLog(QByteArray(data).replace("nihility-center-activate: start\n", "nihility-center: installing\n"));
        // The first line of the helper: the password was right.
        if (m_asking && m_answer.contains("nihility-center-activate: start")) {
            m_asking = false;
            emit stateChanged();
        }
        if (m_checking && m_answer.contains("nihility-center-activate: start")) {
            m_checking = false;
            m_lastLine.clear();
            emit logChanged();
            setState(u"activating"_s);
        }
    });
    const auto end = [this, done](int code) {
        m_process->deleteLater();
        m_process = nullptr;
        done(code);
    };
    connect(m_process, &QProcess::finished, this, [end](int code, QProcess::ExitStatus status) {
        end(status == QProcess::NormalExit ? code : 1);
    });
    connect(m_process, &QProcess::errorOccurred, this, [end](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end(127);
    });
    QProcess *process = m_process;
    process->start(program, arguments);
    return process;
}

void Store::finishActivation(int code)
{
    if (!m_task.isEmpty() && !updating() && !rebuilding() && !switching() && !sizing()) {
        looked(code);
        return;
    }
    if (restoring() && (code == 0 || code == 100)) {
        startHelper(backupHelper(), { m_setup.flake, u"finish"_s, m_source, m_backups }, [this, code](int copied) {
            // The journal stays: the next start tries once more.
            finish(copied != 0 ? u"failed"_s : code == 0 ? u"done"_s : u"reboot"_s, copied != 0 ? u"half"_s : QString());
        });
        return;
    }
    if (code == 0)
        finish(u"done"_s);
    else if (code == 100)
        finish(u"reboot"_s);
    else
        finish(u"failed"_s, u"activation"_s);
}

void Store::cancel()
{
    if (m_state == "password"_L1 && !m_checking) {
        finish(u"idle"_s);
        return;
    }
    // Once the password is right, pkexec belongs to root and this is refused: a change that started is never cut.
    if (m_asking && m_process && m_state == "activating"_L1) {
        if (::kill(m_process->processId(), SIGTERM) == 0)
            setState(u"cancelling"_s);
        return;
    }
    if (m_state != "building"_L1 || !m_process)
        return;
    const qint64 group = m_process->processId();
    setState(u"cancelling"_s);
    connect(m_process, &QProcess::finished, this, [this] { finish(u"idle"_s); });
    ::kill(-group, SIGTERM);
}

void Store::finish(const QString &state, const QString &problem)
{
    m_trial = false;
    if (state == "done"_L1 || state == "reboot"_L1) {
        // Only a change that worked goes in the history.
        if (!m_settingUp && !m_saved.isEmpty() && m_saved.first().path == m_setup.file && m_saved.first().existed)
            saveHistory(m_saved.first().content);
        m_saved.clear();
        QFile::remove(journal());
        // What was downloaded in advance is installed, or the person left it: the disk gets its place back.
        if (updating())
            QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/nihilityos/next-version"_s);
        QSet<QString> left;
        if (!m_remove.isEmpty() && readList(left)) {
            QSet<QString> applications;
            for (const QString &key : std::as_const(left))
                applications.insert(application(key));
            QStringList gone;
            for (const QString &key : std::as_const(m_remove))
                if (!applications.contains(application(key)))
                    gone << key;
            emit removed(gone);
        }
        m_add.clear();
        m_remove.clear();
        m_caches.clear();
        m_branches.clear();
        m_settings.clear();
        m_sources.clear();
        m_refresh.clear();
    } else {
        restoreFiles();
        if (restoring() && problem != "half"_L1) {
            QFile::remove(journal());
            QDir(m_source).removeRecursively();
        }
        if (state == "idle"_L1) {
            m_source.clear();
            m_task.clear();
        }
        if (m_settingUp)
            m_setup = {};
        // A cancelled change has no message to close.
        m_settingUp = m_settingUp && state != "idle"_L1;
    }
    setState(state, problem);
    reload();
}

void Store::acknowledge()
{
    if (m_process || busy())
        return;
    m_settingUp = false;
    m_source.clear();
    m_task.clear();
    setState(u"idle"_s);
}

void Store::setState(const QString &state, const QString &problem)
{
    m_state = state;
    m_problem = problem;
    if (m_lock.held() && !busy()) {
        m_lock.release();
        announce();
    }
    emit stateChanged();
}

void Store::appendLog(const QByteArray &data)
{
    static const QRegularExpression colors(u"\x1b\\[[0-9;?]*[A-Za-z]"_s);
    const QString read = m_letters(data); // a letter like "é" can come in two parts
    QString text = QString(read).remove(colors);
    text.replace(u'\r', u'\n');
    m_log += text;
    // The console only shows the end.
    m_painted += QString(read).replace(u'\r', u'\n');
    if (m_painted.size() > 40000)
        m_painted = m_painted.sliced(m_painted.indexOf(u'\n', m_painted.size() - 20000) + 1);
    if (m_log.size() > 200000)
        m_log = m_log.last(150000);
    const QStringList lines = text.split(u'\n', Qt::SkipEmptyParts);
    // The marks between the steps are for the log, not for the window.
    if (!lines.isEmpty() && !lines.last().startsWith("nihility-center: "_L1))
        m_lastLine = lines.last().trimmed();
    emit logChanged();
}

// ---- Details ---- //

QString Store::address(const QString &channel) const
{
    const Channels::Pin pin = m_channels ? m_channels->pin(m_channels->from(channel)) : Channels::Pin();
    return pin.valid() ? u"github:NixOS/nixpkgs/"_s + pin.commit : m_channels ? m_channels->input() : QString();
}

void Store::examine(const QStringList &keys, const QString &channel)
{
    // Written in the question: only real names.
    QString names;
    for (const QString &key : keys)
        if (validKey(key) && key.startsWith("nix:"_L1))
            names += u'"' + key.section(u':', 1) + u"\" "_s;
    if (names.isEmpty() || !m_setup.valid() || !m_channels) {
        QMetaObject::invokeMethod(this, [this, keys, channel] { emit examined(keys, channel, {}); }, Qt::QueuedConnection);
        return;
    }
    const QString source = m_channels->from(channel);
    QString nixpkgs = address(channel);
    // What is installed can be older than the channel of today.
    if (keys.size() == 1 && !source.isEmpty() && m_installed.contains(keys.first()) && savedChannel(keys.first()) == source)
        nixpkgs = u"github:NixOS/nixpkgs/"_s + savedChannels()[source]["commit"_L1].toString();
    const QString question = u"ps: let safe = default: value: let r = builtins.tryEval (builtins.deepSeq value value); in if r.success then r.value else default; "
                             "one = name: let r = builtins.tryEval (let p = ps.lib.attrByPath (ps.lib.splitString \".\" name) null ps; in if ps.lib.isDerivation p then p else null); "
                             "p = r.value; m = p.meta or { }; h = m.homepage or \"\"; in "
                             "if !r.success || p == null then { missing = true; } else { "
                             "version = safe \"\" (p.version or \"\"); homepage = safe \"\" (if builtins.isList h then builtins.head (h ++ [ \"\" ]) else h); "
                             "unfree = safe false (m.unfree or false); broken = safe false (m.broken or false); insecure = safe false (m.insecure or false); "
                             "unsupported = safe false (m.unsupported or false); path = safe \"\" p.outPath; }; "
                             "in builtins.listToAttrs (map (name: { name = \"nix:\" + name; value = one name; }) [ "_s + names + u"])"_s;
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process, keys, channel](int code) {
        const QJsonObject answer = code == 0 ? QJsonDocument::fromJson(process->readAllStandardOutput()).object() : QJsonObject();
        process->deleteLater();
        emit examined(keys, channel, answer.toVariantMap());
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, keys, channel](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        emit examined(keys, channel, {});
    });
    // Without this, the path of a proprietary package cannot be read.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"NIXPKGS_ALLOW_UNFREE"_s, u"1"_s);
    process->setProcessEnvironment(environment);
    const QString system = QSysInfo::buildCpuArchitecture() == "arm64"_L1 ? u"aarch64-linux"_s : u"x86_64-linux"_s;
    process->start(u"nix"_s,
        { u"--extra-experimental-features"_s, u"nix-command flakes"_s, u"eval"_s, u"--impure"_s, u"--json"_s, u"--inputs-from"_s,
            m_setup.flake, nixpkgs + u"#legacyPackages."_s + system, u"--apply"_s, question });
}
