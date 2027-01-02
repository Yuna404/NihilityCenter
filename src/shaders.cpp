#include "shaders.h"

#include "desktop.h"
#include "protons.h"

#include <QCoreApplication>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThreadPool>

#include <algorithm>
#include <numeric>
#include <sys/stat.h>

using namespace Qt::StringLiterals;

namespace {

QByteArray content(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// What is in a folder that keeps shaders. Steam also puts the videos of games there: those are not shaders, and stay.
QFileInfoList inside(const QString &folder)
{
    QFileInfoList list = QDir(folder).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    list.removeIf([](const QFileInfo &one) { return one.fileName() == "fozmediav1"_L1; });
    return list;
}

// The room on the disk: the drivers make large files that are mostly empty.
double room(const QFileInfo &one)
{
    const auto blocks = [](const QString &path) {
        struct stat found;
        return lstat(QFile::encodeName(path).constData(), &found) == 0 ? double(found.st_blocks) * 512 : 0;
    };
    double size = blocks(one.filePath());
    if (one.isDir() && !one.isSymLink())
        for (QDirIterator files(one.filePath(), QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); files.hasNext();)
            size += blocks(files.next());
    return size;
}

double total(const QString &folder)
{
    double size = 0;
    for (const QFileInfo &one : inside(folder))
        size += room(one);
    return size;
}

// The folder itself stays: the programs that are open still write in it.
void empty(const QString &folder)
{
    for (const QFileInfo &one : inside(folder)) {
        if (one.isDir() && !one.isSymLink())
            removeFolder(one.filePath());
        else
            QFile::remove(one.filePath());
    }
}

// One folder for each game, on each disk.
QMultiMap<QString, QString> gameFolders()
{
    QMultiMap<QString, QString> found;
    static const QRegularExpression number(u"^\\d+$"_s);
    for (const QString &library : Shaders::libraries())
        for (const QFileInfo &one : QDir(library + u"/shadercache"_s).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks))
            if (number.match(one.fileName()).hasMatch())
                found.insert(one.fileName(), one.filePath());
    return found;
}

QString gameName(const QString &id)
{
    static const QRegularExpression name(u"\"name\"\\s*\"([^\"]*)\""_s);
    for (const QString &library : Shaders::libraries())
        if (const QString found = name.match(QString::fromUtf8(content(library + u"/appmanifest_"_s + id + u".acf"_s))).captured(1); !found.isEmpty())
            return found;
    return {};
}

} // namespace

bool Shaders::gameRuns()
{
    for (const QString &process : QDir(u"/proc"_s).entryList({ u"[0-9]*"_s }, QDir::Dirs)) {
        const QByteArray name = content(u"/proc/"_s + process + u"/comm"_s);
        // Every Windows game has a wineserver, and Steam starts each game with "reaper SteamLaunch". fossilize_replay prepares shaders.
        if (name.startsWith("wineserver") || name.startsWith("fossilize_repla") || (name.startsWith("reaper") && content(u"/proc/"_s + process + u"/cmdline"_s).split('\0').contains("SteamLaunch")))
            return true;
    }
    return false;
}

Shaders::Shaders(QObject *parent)
    : QObject(parent)
{
}

QStringList Shaders::driverFolders()
{
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    QStringList places;
    for (const QString &base : { cache, qEnvironmentVariable("MESA_SHADER_CACHE_DIR") })
        if (!base.isEmpty())
            for (const auto name : { "mesa_shader_cache"_L1, "mesa_shader_cache_db"_L1, "mesa_shader_cache_sf"_L1 })
                places << base + u'/' + name;
    // Another place chosen by hand has the same name inside.
    for (const QString &base : { cache + u"/nvidia"_s, QDir::homePath() + u"/.nv"_s, qEnvironmentVariable("__GL_SHADER_DISK_CACHE_PATH") })
        if (!base.isEmpty())
            places << base + u"/GLCache"_s;
    QStringList found;
    for (const QString &place : std::as_const(places))
        if (const QString real = QFileInfo(place).canonicalFilePath(); !real.isEmpty() && QFileInfo(real).isDir() && !found.contains(real))
            found << real;
    return found;
}

QStringList Shaders::libraries()
{
    QStringList found;
    const QString steam = Protons::steamFolder();
    if (steam.isEmpty())
        return found;
    QStringList places { steam };
    static const QRegularExpression path(u"\"path\"\\s*\"([^\"]*)\""_s);
    for (auto it = path.globalMatch(QString::fromUtf8(content(steam + u"/steamapps/libraryfolders.vdf"_s))); it.hasNext();)
        places << it.next().captured(1).replace(u"\\\\"_s, u"\\"_s);
    for (const QString &place : std::as_const(places))
        if (const QString real = QFileInfo(place + u"/steamapps"_s).canonicalFilePath(); !real.isEmpty() && !found.contains(real))
            found << real;
    return found;
}

bool Shaders::look()
{
    const bool playing = gameRuns();
    if (playing != m_playing) {
        m_playing = playing;
        emit changed();
    }
    return m_playing;
}

void Shaders::measure()
{
    if (m_state != "measuring"_L1 && !busy())
        run(u"measuring"_s, {});
}

void Shaders::clear(const QString &what)
{
    if (m_state == "ready"_L1 && !look())
        run(u"clearing"_s, what);
}

// Thousands of files: not in the thread of the window.
void Shaders::run(const QString &state, const QString &what)
{
    const double before = std::accumulate(m_games.cbegin(), m_games.cend(), m_driver, [](double sum, const QVariant &game) { return sum + game.toMap()[u"size"_s].toDouble(); });
    m_state = state;
    emit changed();
    QThreadPool::globalInstance()->start([self = QPointer(this), what, before] {
        const QStringList folders = driverFolders();
        if (what == "driver"_L1)
            for (const QString &folder : folders)
                empty(folder);
        const QMultiMap<QString, QString> places = gameFolders();
        QMap<QString, double> sizes;
        for (auto it = places.cbegin(); it != places.cend(); ++it) {
            if (what == "steam"_L1 || what == it.key())
                empty(it.value());
            sizes[it.key()] += total(it.value());
        }
        double driver = 0;
        for (const QString &folder : folders)
            driver += total(folder);
        double all = driver;
        QVariantList games;
        for (auto it = sizes.cbegin(); it != sizes.cend(); ++it)
            if (it.value() > 0) {
                all += it.value();
                games << QVariantMap { { u"id"_s, it.key() }, { u"name"_s, gameName(it.key()) }, { u"size"_s, it.value() } };
            }
        std::ranges::stable_sort(games, [](const QVariant &one, const QVariant &other) { return one.toMap()[u"size"_s].toDouble() > other.toMap()[u"size"_s].toDouble(); });
        const bool playing = gameRuns();
        QMetaObject::invokeMethod(qApp, [=] {
            if (!self)
                return;
            self->m_folders = folders;
            self->m_driver = driver;
            self->m_games = games;
            self->m_playing = playing;
            if (!what.isEmpty())
                self->m_freed = std::max(0.0, before - all);
            self->m_state = u"ready"_s;
            emit self->changed();
        });
    });
}
