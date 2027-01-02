#include "keeper.h"

#include "changelock.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrentRun>

#include <algorithm>
#include <map>
#include <set>

#include <linux/fs.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

using namespace Qt::StringLiterals;
namespace fs = std::filesystem;

namespace {

constexpr qint64 day = 86400;
constexpr char goneName[] = "gone";

// Folders that programs make again by themselves, and files that only live for a moment.
bool ignoredFolder(const fs::path &path)
{
    static const std::set<std::string> names { "node_modules", "__pycache__", "venv" };
    const std::string name = path.filename();
    std::error_code error;
    return name.starts_with('.') || names.contains(name) || fs::exists(path / "CACHEDIR.TAG", error);
}

bool ignoredFile(const std::string &name)
{
    if (name.starts_with('.') || name.starts_with("~$") || name.ends_with('~'))
        return true;
    return std::ranges::any_of(std::initializer_list<const char *> { ".tmp", ".part", ".crdownload", ".swp" }, [&](const char *end) { return name.ends_with(end); });
}

// A name of a version is a number, and nothing else.
qint64 number(const std::string &name)
{
    return !name.empty() && name.size() < 15 && name.find_first_not_of("0123456789") == std::string::npos ? std::stoll(name) : 0;
}

bool regular(const fs::path &path, struct stat *info)
{
    return ::lstat(path.c_str(), info) == 0 && S_ISREG(info->st_mode);
}

// Only when it is sure: a folder that cannot be read is not a deleted one.
bool missing(const fs::path &path)
{
    struct stat info {};
    return ::lstat(path.c_str(), &info) != 0 && (errno == ENOENT || errno == ENOTDIR);
}

// The file is not there anymore: nothing, or a folder that took its name.
bool left(const fs::path &path)
{
    struct stat info {};
    return missing(path) || (::lstat(path.c_str(), &info) == 0 && !S_ISREG(info.st_mode));
}

bool same(const struct stat &a, const struct stat &b)
{
    return a.st_size == b.st_size && a.st_mtim.tv_sec == b.st_mtim.tv_sec && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec;
}

// The same content, the same date. The target appears whole, or not at all. 0, or the error.
int clone(const fs::path &source, const fs::path &target, mode_t mode = 0, bool replace = false)
{
    const int from = ::open(source.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (from < 0)
        return errno;
    struct stat info {};
    const fs::path draft = target.parent_path() / (".nihility-" + std::to_string(::getpid()) + ".tmp");
    int to = -1;
    int error = 0;
    if (::fstat(from, &info) != 0 || !S_ISREG(info.st_mode))
        error = EINVAL;
    else if ((to = ::open(draft.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600)) < 0)
        error = errno;
    else {
        const timespec times[2] { info.st_atim, info.st_mtim };
        if ((info.st_size > 0 && ::ioctl(to, FICLONE, from) != 0) || ::fchmod(to, mode ? mode : info.st_mode & 0777) != 0 || ::futimens(to, times) != 0)
            error = errno;
        // Without "replace", a file that came meanwhile is never lost.
        else if ((replace ? ::rename(draft.c_str(), target.c_str()) : ::link(draft.c_str(), target.c_str())) != 0)
            error = errno;
    }
    ::close(from);
    if (to >= 0) {
        ::close(to);
        ::unlink(draft.c_str());
    }
    return error;
}

qint64 freeSpace(const fs::path &path)
{
    struct statvfs info {};
    return ::statvfs(path.c_str(), &info) == 0 ? qint64(info.f_bavail) * qint64(info.f_frsize) : 0;
}

} // namespace

// ---- The Copies ---- //

bool KeptFiles::possible() const
{
    std::error_code error;
    fs::create_directories(m_root, error);
    fs::permissions(m_root, fs::perms::owner_all, error);
    const fs::path one = m_root / "probe";
    const fs::path two = m_root / "probe-copy";
    ::unlink(two.c_str());
    QFile file(QString::fromStdString(one.string()));
    if (!file.open(QIODevice::WriteOnly) || file.write(QByteArray(8192, 'n')) != 8192)
        return false;
    file.close();
    const bool works = clone(one, two) == 0;
    ::unlink(one.c_str());
    ::unlink(two.c_str());
    return works;
}

fs::path KeptFiles::place(const std::string &path, qint64 id) const
{
    return store(path) / std::to_string(id);
}

KeptFiles::File KeptFiles::file(const std::string &path) const
{
    File file { path, {}, 0 };
    std::error_code error;
    for (auto it = fs::directory_iterator(store(path), error); !error && it != fs::directory_iterator(); it.increment(error)) {
        struct stat info {};
        const std::string name = it->path().filename();
        if (!regular(it->path(), &info))
            continue;
        if (const qint64 id = number(name); id > 0)
            file.versions.push_back({ id, info.st_mtim.tv_sec, info.st_size });
        else if (name == goneName)
            file.gone = info.st_mtim.tv_sec;
    }
    std::ranges::sort(file.versions, std::greater(), &Version::id);
    return file;
}

std::vector<KeptFiles::File> KeptFiles::files() const
{
    // In <root>/v, a folder is a file or a folder of the user, and a plain file is always a version.
    std::vector<File> files;
    std::error_code error;
    const fs::path top = m_root / "v";
    for (auto it = fs::recursive_directory_iterator(top, fs::directory_options::skip_permission_denied, error); !error && it != fs::recursive_directory_iterator(); it.increment(error))
        if (it->is_directory(error) && !it->is_symlink(error))
            if (File found = file(it->path().lexically_relative(top)); !found.versions.empty())
                files.push_back(std::move(found));
    return files;
}

std::string KeptFiles::missingFolder(const std::string &path) const
{
    std::string found;
    for (fs::path folder = fs::path(path).parent_path(); !folder.empty() && missing(m_home / folder); folder = folder.parent_path())
        found = folder;
    return found;
}

// A new version, when the file is not the same as the last one.
bool KeptFiles::keep(const std::string &path, qint64 now, int *error) const
{
    const File before = file(path);
    struct stat info {};
    struct stat last {};
    if (!regular(m_home / path, &info))
        return false;
    if (!before.versions.empty() && regular(place(path, before.versions.front().id), &last) && same(info, last)) {
        if (before.gone)
            ::unlink((store(path) / goneName).c_str());
        return false;
    }
    std::error_code ignored;
    fs::create_directories(store(path), ignored);
    const qint64 id = before.versions.empty() ? now : std::max(now, before.versions.front().id + 1);
    *error = clone(m_home / path, place(path, id));
    if (*error) {
        drop(path, {});
        return false;
    }
    ::unlink((store(path) / goneName).c_str());
    return true;
}

// Removes one file of the index, then the folders that are empty.
void KeptFiles::drop(const std::string &path, const std::string &name) const
{
    if (!name.empty())
        ::unlink((store(path) / name).c_str());
    for (fs::path folder = path; !folder.empty() && ::rmdir(store(folder).c_str()) == 0;)
        folder = folder.parent_path();
}

KeptFiles::Pass KeptFiles::pass(const QStringList &folders, qint64 now, const Limits &limits) const
{
    Pass result;
    std::error_code error;
    fs::create_directories(m_root / "v", error);
    fs::permissions(m_root, fs::perms::owner_all, error);
    ChangeLock lock(QString::fromStdString((m_root / "lock").string()));
    if (!lock.take()) {
        result.busy = true;
        return result;
    }

    // ---- What Left ---- //
    const std::vector<File> files = this->files();
    bool changed = false;
    std::map<std::string, const File *> known;
    std::multimap<std::pair<qint64, qint64>, std::string> left; // date and size, to follow a file that only moved
    std::vector<std::string> newlyGone;
    for (const File &file : files) {
        known.emplace(file.path, &file);
        if (!::left(m_home / file.path))
            continue;
        struct stat info {};
        if (!file.gone)
            newlyGone.push_back(file.path);
        if (regular(place(file.path, file.versions.front().id), &info) && info.st_size > 0)
            left.emplace(std::pair(qint64(info.st_mtim.tv_sec) * 1'000'000'000 + info.st_mtim.tv_nsec, qint64(info.st_size)), file.path);
    }

    // ---- What Is There ---- //
    result.full = freeSpace(m_root) < limits.free;
    for (const QString &folder : folders) {
        if (result.full)
            break;
        const fs::path top = QFile::encodeName(folder).toStdString();
        for (auto it = fs::recursive_directory_iterator(top, fs::directory_options::skip_permission_denied, error); !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
            struct stat info {};
            const fs::path path = it->path();
            if (::lstat(path.c_str(), &info) != 0)
                continue;
            if (S_ISDIR(info.st_mode)) {
                if (ignoredFolder(path))
                    it.disable_recursion_pending();
                continue;
            }
            const std::string name = path.lexically_relative(m_home);
            // A name that the interface cannot write would never come back.
            if (!S_ISREG(info.st_mode) || info.st_size > limits.file || ignoredFile(path.filename()) || QFile::encodeName(QFile::decodeName(name.c_str())).toStdString() != name)
                continue;
            // Most files did not change: nothing more is read for them.
            struct stat newest {};
            const auto before = known.find(name);
            if (before != known.end() && before->second->gone)
                changed = true; // it is back
            else if (before != known.end() && regular(place(name, before->second->versions.front().id), &newest) && same(info, newest))
                continue;
            if (before == known.end()) {
                const auto [first, last] = left.equal_range({ qint64(info.st_mtim.tv_sec) * 1'000'000'000 + info.st_mtim.tv_nsec, info.st_size });
                if (first != last && std::next(first) == last) {
                    const std::string from = first->second;
                    fs::create_directories(store(name), error);
                    const File old = file(from);
                    for (const Version &version : old.versions)
                        ::rename(place(from, version.id).c_str(), place(name, version.id).c_str());
                    drop(from, goneName);
                    std::erase(newlyGone, from);
                    left.erase(first);
                    changed = true;
                    error.clear();
                }
            }
            int problem = 0;
            if (keep(name, now, &problem))
                ++result.kept;
            else if (problem == ENOSPC || problem == EDQUOT) {
                result.full = true;
                break;
            } else if (problem == EXDEV || problem == EOPNOTSUPP) {
                result.refused << folder;
                break;
            }
        }
        error.clear();
    }

    for (const std::string &path : newlyGone) {
        const fs::path mark = store(path) / goneName;
        if (const int file = ::open(mark.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0600); file >= 0) {
            const timespec times[2] { { now, 0 }, { now, 0 } };
            ::futimens(file, times);
            ::close(file);
        }
    }
    clean(changed || result.kept || !newlyGone.empty() ? this->files() : files, now, limits);
    return result;
}

// The last version of a file that is still there always stays: it takes no place.
void KeptFiles::clean(std::vector<File> files, qint64 now, const Limits &limits) const
{
    struct Old {
        qint64 until; // when it stopped being the real one
        qint64 size;
        std::string path;
        qint64 id;
    };
    std::vector<Old> olds;
    qint64 total = 0;
    const auto remove = [&](const std::string &path, qint64 id) {
        ::unlink(place(path, id).c_str());
        if (file(path).versions.empty())
            drop(path, goneName);
    };
    for (const File &file : files) {
        qint64 until = file.gone;
        qint64 seen = -1;
        for (const Version &version : file.versions) {
            const qint64 next = version.id;
            if (until > 0) {
                const qint64 age = now - until;
                // After one day, one version a day is enough: the last one of that day.
                const bool crowded = until != file.gone && age > day && until / day == seen;
                if (age > limits.days * day || crowded)
                    remove(file.path, version.id);
                else {
                    olds.push_back({ until, version.size, file.path, version.id });
                    total += version.size;
                    seen = until / day;
                }
            }
            until = next;
        }
    }
    std::ranges::sort(olds, {}, &Old::until);
    for (const Old &old : olds) {
        if (total <= limits.old)
            break;
        remove(old.path, old.id);
        total -= old.size;
    }
}

QString KeptFiles::restore(const std::string &path, qint64 id, qint64 now) const
{
    ChangeLock lock(QString::fromStdString((m_root / "lock").string()));
    if (!lock.take())
        return u"busy"_s;
    const fs::path target = m_home / path;
    struct stat info {};
    if (!regular(place(path, id), &info))
        return u"unreadable"_s;
    const bool there = !missing(target);
    if (there) {
        // What is there now can come back too.
        int problem = 0;
        if (!regular(target, &info))
            return u"taken"_s;
        keep(path, now, &problem);
        if (problem)
            return u"unreadable"_s;
    } else {
        std::error_code error;
        fs::create_directories(target.parent_path(), error);
        if (error)
            return u"taken"_s;
    }
    if (clone(place(path, id), target, 0, there))
        return u"unreadable"_s;
    // The one that came back becomes the last version.
    int problem = 0;
    keep(path, now, &problem);
    return {};
}

bool KeptFiles::copyTo(const std::string &path, qint64 id, const fs::path &target) const
{
    return clone(place(path, id), target, 0400, true) == 0;
}

bool KeptFiles::forget(const std::string &path) const
{
    ChangeLock lock(QString::fromStdString((m_root / "lock").string()));
    if (path.empty() || fs::path(path).lexically_normal().string().starts_with("..") || path.starts_with('/') || !lock.take())
        return false;
    std::error_code error;
    fs::remove_all(store(path), error);
    drop(fs::path(path).parent_path(), {});
    return !error;
}

bool KeptFiles::forgetAll() const
{
    ChangeLock lock(QString::fromStdString((m_root / "lock").string()));
    std::error_code error;
    return lock.take() && (fs::remove_all(m_root / "v", error), !error);
}

// ---- The Page ---- //

namespace {

QString home()
{
    const QString path = QDir(QDir::homePath()).canonicalPath();
    return path.isEmpty() ? QDir::homePath() : path;
}

KeptFiles place()
{
    return { QFile::encodeName(home()).toStdString(), QFile::encodeName(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/nihility-center/files"_s).toStdString() };
}

QSettings settings()
{
    return QSettings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/nihility-center/files.ini"_s, QSettings::IniFormat);
}

// Inside of the home, and not the home itself.
bool inside(const QString &path)
{
    return path.startsWith(home() + u'/');
}

QStringList chosen()
{
    QSettings settings = ::settings();
    if (settings.contains("folders"))
        return settings.value("folders").toStringList();
    QStringList folders;
    for (const auto kind : { QStandardPaths::DocumentsLocation, QStandardPaths::DesktopLocation, QStandardPaths::PicturesLocation })
        if (const QString path = QFileInfo(QStandardPaths::writableLocation(kind)).canonicalFilePath(); inside(path) && !folders.contains(path))
            folders << path;
    return folders;
}

KeptFiles::Pass passNow()
{
    const KeptFiles::Pass result = place().pass(chosen(), QDateTime::currentSecsSinceEpoch(), {});
    if (!result.busy) {
        QSettings settings = ::settings();
        settings.setValue("last", QDateTime::currentSecsSinceEpoch());
        settings.setValue("refused", result.refused);
        settings.setValue("full", result.full);
    }
    return result;
}

std::string bytes(const QString &path)
{
    return QFile::encodeName(path).toStdString();
}

QString text(const std::string &path)
{
    return QFile::decodeName(path.c_str());
}

// The copy that an application shows. A forgotten file leaves it too.
QString opened()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/nihility-center/opened"_s;
}

} // namespace

Keeper::Keeper(QObject *parent)
    : QObject(parent)
    , m_kept(place())
{
}

int Keeper::run()
{
    if (settings().value("on").toBool())
        passNow();
    return 0;
}

bool Keeper::on() const
{
    return settings().value("on").toBool();
}

QVariantList Keeper::folders() const
{
    const QStringList refused = settings().value("refused").toStringList();
    QVariantList list;
    for (const QString &path : chosen())
        list << QVariantMap { { u"path"_s, path }, { u"name"_s, QFileInfo(path).fileName() }, { u"home"_s, u"~"_s + path.mid(home().size()) }, { u"state"_s, refused.contains(path) ? u"refused"_s : QString() } };
    return list;
}

QVariantMap Keeper::summary() const
{
    qint64 old = 0;
    for (const KeptFiles::File &file : m_files)
        for (size_t i = file.gone ? 0 : 1; i < file.versions.size(); ++i)
            old += file.versions[i].size;
    QSettings settings = ::settings();
    const qint64 last = settings.value("last").toLongLong();
    return { { u"files"_s, int(m_files.size()) }, { u"old"_s, double(old) }, { u"full"_s, settings.value("full").toBool() },
        { u"last"_s, last ? QVariant(QDateTime::fromSecsSinceEpoch(last)) : QVariant() } };
}

void Keeper::work(const std::function<void()> &job, const std::function<void()> &done)
{
    if (m_busy)
        return;
    m_busy = true;
    emit changed();
    auto *watcher = new QFutureWatcher<std::vector<KeptFiles::File>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, done] {
        m_files = watcher->result();
        watcher->deleteLater();
        m_busy = false;
        emit changed();
        if (done)
            done();
    });
    watcher->setFuture(QtConcurrent::run([job, kept = m_kept] {
        job();
        return kept.files();
    }));
}

void Keeper::refresh()
{
    m_possible = m_possible || m_kept.possible();
    const bool pass = m_possible && on();
    work([pass] { if (pass) passNow(); });
}

void Keeper::setOn(bool on)
{
    // Written down: a folder that is deleted whole stays in the list.
    settings().setValue("folders", chosen());
    settings().setValue("on", on);
    emit changed();
    if (on)
        refresh();
}

QString Keeper::addFolder(const QString &url)
{
    const QString path = QFileInfo(QUrl(url).isLocalFile() ? QUrl(url).toLocalFile() : url).canonicalFilePath();
    QStringList folders = chosen();
    if (!inside(path))
        return u"outside"_s;
    for (const QString &folder : folders)
        if (path == folder || path.startsWith(folder + u'/'))
            return u"already"_s;
    // The new one holds them.
    folders.removeIf([&](const QString &folder) { return folder.startsWith(path + u'/'); });
    settings().setValue("folders", folders << path);
    refresh();
    return {};
}

void Keeper::removeFolder(const QString &path)
{
    QStringList folders = chosen();
    if (m_busy || !folders.removeOne(path))
        return;
    settings().setValue("folders", folders);
    work([kept = m_kept, name = bytes(path.mid(home().size() + 1))] { kept.forget(name); });
}

QVariantList Keeper::find(const QString &words, bool gone) const
{
    const QString wanted = words.trimmed();
    QMap<QString, QVariantMap> whole;
    QVariantList list;
    for (const KeptFiles::File &file : m_files) {
        if (gone != (file.gone > 0) || (!gone && file.versions.size() < 2))
            continue;
        const QString path = text(file.path);
        if (!wanted.isEmpty() && !path.contains(wanted, Qt::CaseInsensitive))
            continue;
        const qint64 date = gone ? file.gone : file.versions.front().saved;
        if (gone && wanted.isEmpty())
            if (const QString folder = text(m_kept.missingFolder(file.path)); !folder.isEmpty()) {
                QVariantMap &line = whole[folder];
                line = { { u"path"_s, folder }, { u"name"_s, folder.section(u'/', -1) }, { u"folder"_s, folder.section(u'/', 0, -2) }, { u"gone"_s, true }, { u"whole"_s, true },
                    { u"date"_s, QDateTime::fromSecsSinceEpoch(std::max(date, line[u"date"_s].toDateTime().toSecsSinceEpoch())) }, { u"count"_s, line[u"count"_s].toInt() + 1 } };
                continue;
            }
        list << QVariantMap { { u"path"_s, path }, { u"name"_s, path.section(u'/', -1) }, { u"folder"_s, path.section(u'/', 0, -2) }, { u"gone"_s, gone }, { u"whole"_s, false },
            { u"date"_s, QDateTime::fromSecsSinceEpoch(date) }, { u"count"_s, int(file.versions.size()) } };
    }
    for (const QVariantMap &line : std::as_const(whole))
        list << line;
    std::ranges::sort(list, std::greater(), [](const QVariant &line) { return line.toMap()[u"date"_s].toDateTime(); });
    return list.mid(0, 300);
}

QVariantList Keeper::versions(const QString &path) const
{
    const KeptFiles::File file = m_kept.file(bytes(path));
    QVariantList list;
    for (const KeptFiles::Version &version : file.versions)
        list << QVariantMap { { u"id"_s, double(version.id) }, { u"date"_s, QDateTime::fromSecsSinceEpoch(version.saved) }, { u"size"_s, double(version.size) },
            { u"current"_s, !file.gone && version.id == file.versions.front().id } };
    return list;
}

QVariantMap Keeper::preview(const QString &path, double id) const
{
    const QString place = text(m_kept.place(bytes(path), qint64(id)));
    static const QStringList pictures { u"png"_s, u"jpg"_s, u"jpeg"_s, u"webp"_s, u"gif"_s, u"bmp"_s };
    if (pictures.contains(QFileInfo(path).suffix().toLower()))
        return { { u"kind"_s, u"image"_s }, { u"url"_s, QUrl::fromLocalFile(place) } };
    QFile file(place);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QByteArray start = file.read(4000);
    if (start.isEmpty() || start.contains('\0') || start.startsWith("%PDF"))
        return {};
    // The end can be in the middle of a letter.
    while (start.size() > 3990 && (start.back() & 0x80))
        start.chop(1);
    const QString words = QString::fromUtf8(start);
    return words.contains(QChar::ReplacementCharacter) ? QVariantMap() : QVariantMap { { u"kind"_s, u"text"_s }, { u"text"_s, words } };
}

// A copy of the copy, that cannot be written: the real one never changes.
void Keeper::openCopy(const QString &path, double id) const
{
    const QString folder = opened();
    QDir(folder).removeRecursively();
    const QString target = folder + u'/' + path.section(u'/', -1);
    if (QDir().mkpath(folder) && m_kept.copyTo(bytes(path), qint64(id), bytes(target)))
        QDesktopServices::openUrl(QUrl::fromLocalFile(target));
}

void Keeper::restore(const QString &path, double id)
{
    auto problem = std::make_shared<QString>();
    work([=, kept = m_kept] { *problem = kept.restore(bytes(path), qint64(id), QDateTime::currentSecsSinceEpoch()); },
        [=, this] { emit restored(path, *problem); });
}

void Keeper::restoreFolder(const QString &path)
{
    auto problem = std::make_shared<QString>();
    work([=, kept = m_kept, files = m_files] {
        for (const KeptFiles::File &file : files)
            if (file.gone && file.path.starts_with(bytes(path) + '/'))
                if (const QString found = kept.restore(file.path, file.versions.front().id, QDateTime::currentSecsSinceEpoch()); !found.isEmpty())
                    *problem = found;
    },
        [=, this] { emit restored(path, *problem); });
}

void Keeper::forget(const QString &path)
{
    QDir(opened()).removeRecursively();
    work([kept = m_kept, name = bytes(path)] { kept.forget(name); });
}

void Keeper::forgetAll()
{
    QDir(opened()).removeRecursively();
    work([kept = m_kept] { kept.forgetAll(); });
}
