#include "backups.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

Backups::Backups(Store *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
}

static QString ownFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::StateLocation) + u"/backups"_s;
}

static QSettings settings()
{
    return QSettings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/nihility-center/settings.ini"_s, QSettings::IniFormat);
}

// Holds backups, or nothing at all. With something else in it, "backups" is a part of the configuration. Same rule in nix/backup.sh.
static bool onlyBackups(const QDir &folder)
{
    const QStringList names = folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    return folder.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot)
        || std::any_of(names.begin(), names.end(), [&](const QString &name) { return folder.exists(name + u"/.backup-date"_s); });
}

// Where the new ones go comes first. Then the places of before, and the one of the terminal: their backups stay in the list.
QStringList Backups::folders() const
{
    QStringList folders = settings().value("backups").toStringList() << ownFolder();
    if (const QDir terminal(m_store->flake() + u"/backups"_s); terminal.exists() && onlyBackups(terminal))
        folders << terminal.path();
    folders.removeDuplicates();
    return folders;
}

QString Backups::folder() const
{
    return folders().first();
}

bool Backups::custom() const
{
    return folder() != ownFolder();
}

// A disk can be unplugged: nothing is written at its empty place.
bool Backups::reachable() const
{
    const QFileInfo place(folder());
    return !custom() || (place.isDir() && place.isWritable());
}

bool Backups::full() const
{
    return QStorageInfo(folder()).bytesAvailable() < 100'000'000;
}

QString Backups::shown(const QString &path) const
{
    return path.startsWith(QDir::homePath() + u'/') ? u'~' + path.mid(QDir::homePath().size()) : path;
}

QString Backups::use(const QString &url)
{
    QString path = url.isEmpty() ? ownFolder() : QFileInfo(QUrl(url).toLocalFile()).canonicalFilePath();
    // Inside a backup: the folder that holds it was meant.
    if (QFile::exists(path + u"/.backup-date"_s))
        path = QFileInfo(path).path();
    if (!url.isEmpty()) {
        const QFileInfo place(path);
        if (path.isEmpty() || !place.isDir() || !place.isWritable())
            return u"backupLocked"_s;
        // A copy of the configuration would hold the copies of before.
        const QString flake = QFileInfo(m_store->flake()).canonicalFilePath();
        if ((path + u'/').startsWith(flake + u'/') && !(path == flake + u"/backups"_s && onlyBackups(QDir(path))))
            return u"backupInside"_s;
    }
    QStringList places = folders();
    places.removeAll(path);
    places.prepend(path);
    settings().setValue("backups", places);
    reload();
    return {};
}

void Backups::reload()
{
    m_items.clear();
    if (m_store->configured()) {
        for (const QString &folder : folders()) {
            for (const QFileInfo &entry : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
                QFile date(entry.filePath() + u"/.backup-date"_s);
                if (!date.open(QIODevice::ReadOnly))
                    continue;
                QFile flake(entry.filePath() + u"/flake.nix"_s);
                m_items << QVariantMap { { u"path"_s, entry.filePath() }, { u"name"_s, entry.fileName() },
                    { u"date"_s, QDateTime::fromString(QString::fromUtf8(date.readAll()).trimmed(), u"yyyy-MM-dd HH:mm:ss"_s) },
                    { u"pinned"_s, QFile::exists(entry.filePath() + u"/.backup-pin"_s) },
                    { u"center"_s, flake.open(QIODevice::ReadOnly) && flake.readAll().contains("nihility-center") } };
            }
        }
    }
    std::stable_sort(m_items.begin(), m_items.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()[u"date"_s].toDateTime() > b.toMap()[u"date"_s].toDateTime();
    });
    emit changed();
}

bool Backups::known(const QString &path) const
{
    return std::any_of(m_items.begin(), m_items.end(), [&](const QVariant &item) { return item.toMap()[u"path"_s] == path; });
}

void Backups::save(const QString &name, bool pin)
{
    if (m_saving || m_store->busy() || !m_store->configured() || !reachable() || !m_store->hold())
        return;
    m_saving = true;
    emit changed();
    run({ u"save"_s, folder(), name, pin ? u"pin"_s : QString() }, [this](bool ok, const QString &output) {
        m_saving = false;
        m_store->letGo();
        reload();
        emit saved(ok ? output.trimmed() : QString());
    });
}

void Backups::pin(const QString &path, bool on)
{
    if (!known(path))
        return;
    QFile file(path + u"/.backup-pin"_s);
    if (on)
        file.open(QIODevice::WriteOnly);
    else
        file.remove();
    file.close();
    reload();
}

void Backups::show(const QString &path)
{
    if (known(path))
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).path()));
}

bool Backups::remove(const QString &path)
{
    // Read on the disk: the terminal can pin it too.
    if (m_store->busy() || !known(path) || QFile::exists(path + u"/.backup-pin"_s))
        return false;
    const bool gone = QDir(path).removeRecursively();
    reload();
    return gone;
}

void Backups::inspect(const QString &path)
{
    const int turn = ++m_turn;
    m_details = { { u"path"_s, path }, { u"ready"_s, false } };
    emit inspected();
    if (!known(path))
        return;
    run({ u"changes"_s, path }, [this, path, turn](bool ok, const QString &output) {
        if (turn != m_turn)
            return;
        QVariantList files;
        for (const QString &line : output.split(u'\n', Qt::SkipEmptyParts)) {
            // rsync: "*deleting", or "+" everywhere for a new one.
            const QString what = line.section(u'/', 0, 0);
            const QString name = line.section(u'/', 1);
            if (name.endsWith(u'/'))
                continue;
            files << QVariantMap { { u"name"_s, name },
                { u"kind"_s, what.startsWith(u'*') ? u"remove"_s : what.contains(u"+++"_s) ? u"add"_s : u"change"_s } };
        }
        m_details = m_store->compare(path);
        m_details.insert({ { u"path"_s, path }, { u"ready"_s, true }, { u"failed"_s, !ok }, { u"files"_s, files } });
        emit inspected();
    });
}

void Backups::restore(const QString &path)
{
    if (!m_saving && known(path))
        m_store->restoreBackup(path, reachable() ? folder() : ownFolder());
}

void Backups::run(const QStringList &arguments, const std::function<void(bool, const QString &)> &done)
{
    auto *process = new QProcess(this);
    process->setStandardInputFile(QProcess::nullDevice());
    process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(process, &QProcess::finished, this, [process, done](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        done(status == QProcess::NormalExit && code == 0, QString::fromUtf8(process->readAllStandardOutput()));
    });
    connect(process, &QProcess::errorOccurred, this, [process, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        done(false, {});
    });
    process->start(Store::backupHelper(), QStringList { m_store->flake() } + arguments);
}
