#include "protons.h"

#include "desktop.h"
#include "markdown.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThreadPool>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

const auto toolFile = "compatibilitytool.vdf"_L1;
// Which file was unpacked in the folder of a Proton.
const auto markFile = ".nihility"_L1;

QByteArray content(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// "proton-1-x86_64.tar.xz" is "proton-1-x86_64".
QString stem(const QString &file)
{
    return file.left(file.lastIndexOf(".tar."_L1));
}

// The builds that work here: not the ones of ARM, nor the "native" ones, that need the folders of another distribution.
QString build(const QString &file)
{
    static const QRegularExpression shape(u"\\.tar\\.(?:xz|gz|zst)$"_s);
    static const QRegularExpression foreign(u"arm64|aarch64|native|source|^wine-"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kind(u"x86_64(?:[_-](v[234]|wow64))?\\.tar"_s);
    if (!shape.match(file).hasMatch() || foreign.match(file).hasMatch())
        return {};
    const QString found = kind.match(file).captured(1);
    return found.isEmpty() ? u"standard"_s : found;
}

QString cacheFile(const QString &id)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/nihility-center/protons/"_s + id + u".json"_s;
}

QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, u"nihility-center"_s);
    request.setTransferTimeout(30000); // without any news, not for the whole download
    return request;
}

// What x86_64_v3 asks for.
bool recentProcessor()
{
    for (const QByteArray &line : content(u"/proc/cpuinfo"_s).split('\n'))
        if (line.startsWith("flags")) {
            const QList<QByteArray> flags = line.mid(line.indexOf(':') + 1).simplified().split(' ');
            return std::ranges::all_of(QList<QByteArray> { "avx", "avx2", "bmi1", "bmi2", "f16c", "fma", "abm", "movbe", "xsave" }, [&](const QByteArray &flag) { return flags.contains(flag); });
        }
    return false;
}

// The folder of a Proton that this application may delete.
bool removable(const QString &name)
{
    const QFileInfo folder(Protons::toolsFolder() + u'/' + name);
    return !name.isEmpty() && !name.contains(u'/') && !name.startsWith(u'.') && !folder.isSymLink() && folder.isDir() && folder.isWritable() && QFileInfo::exists(folder.filePath() + u'/' + toolFile);
}

// The name that a Proton gives itself in its toolFile.
const QRegularExpression &toolName()
{
    static const QRegularExpression name(u"\"compat_tools\"\\s*\\{\\s*(?://[^\\n]*\\n\\s*)*\"([^\"]+)\""_s);
    return name;
}

// In the folder of Steam, for a Proton that stays on the latest version.
QString followedFolder(const QString &id, const QString &channel, const QString &build)
{
    return u"proton-"_s + id + u"-latest"_s + (channel == "nightly"_L1 ? u"-nightly"_s : QString()) + (build == "standard"_L1 ? QString() : u'-' + build);
}

} // namespace

Protons::Protons(QObject *parent, const QString &list)
    : QObject(parent)
    , m_recent(recentProcessor())
{
    const QJsonArray families = QJsonDocument::fromJson(content(list.isEmpty() ? qEnvironmentVariable("NIHILITY_CENTER_PROTONS", u":/qt/qml/NihilityCenter/data/protons.json"_s) : list)).array();
    for (const QJsonValue &one : families)
        m_families << Family { one["id"_L1].toString(), one["name"_L1].toString(), one["place"_L1].toString(), one["page"_L1].toString(), QUrl(one["releases"_L1].toString()), one["downloads"_L1].toString(),
            QRegularExpression(one["strip"_L1].toString()), QRegularExpression(one["folder"_L1].toString(), QRegularExpression::CaseInsensitiveOption), {}, {} };
    m_network.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
}

Protons::~Protons()
{
    clean();
}

// ---- Folders ---- //

QString Protons::steamFolder()
{
    const QString home = QDir::homePath();
    for (const QString &folder : { home + u"/.steam/steam"_s, QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/Steam"_s,
             home + u"/.var/app/com.valvesoftware.Steam/data/Steam"_s, home + u"/.var/app/com.valvesoftware.Steam/.local/share/Steam"_s })
        for (const auto part : { "steamapps"_L1, "ubuntu12_32"_L1 })
            if (QFileInfo(folder + u'/' + part).isDir())
                return QFileInfo(folder).canonicalFilePath();
    return {};
}

QString Protons::toolsFolder()
{
    const QString steam = steamFolder();
    return steam.isEmpty() ? QString() : steam + u"/compatibilitytools.d"_s;
}

QString Protons::twintailFolder()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/twintaillauncher/compatibility/runners"_s;
    return QFileInfo(folder).isDir() ? folder : QString();
}

// Links in the folder of TwintailLauncher to the Protons that this application installed: nothing is there twice.
// What it downloaded itself is never touched.
void Protons::share()
{
    const QString runners = twintailFolder();
    const QString tools = toolsFolder();
    if (runners.isEmpty() || tools.isEmpty())
        return;
    for (const QFileInfo &one : QDir(runners).entryInfoList(QDir::Dirs | QDir::Files | QDir::System | QDir::NoDotAndDotDot))
        if (one.isSymLink() && !one.exists() && one.symLinkTarget().startsWith(tools + u'/'))
            QFile::remove(one.filePath());
    for (const QString &name : QDir(tools).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks))
        if (QFileInfo::exists(tools + u'/' + name + u'/' + markFile))
            QFile::link(tools + u'/' + name, runners + u'/' + name); // refuses when the name is taken
}

QVariantList Protons::own(const Family &family) const
{
    QVariantList list;
    const QString tools = toolsFolder();
    if (tools.isEmpty())
        return list;
    for (const QString &name : QDir(tools).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed)) {
        const QString folder = tools + u'/' + name;
        if (!QFileInfo::exists(folder + u'/' + toolFile))
            continue;
        const QJsonObject mark = QJsonDocument::fromJson(content(folder + u'/' + markFile)).object();
        const QString from = mark["family"_L1].toString();
        if (from == family.id && name == followedFolder(from, mark["channel"_L1].toString(), mark["build"_L1].toString()))
            continue; // in follows()
        if (from.isEmpty() ? !family.folder.match(name).hasMatch() : from != family.id)
            continue;
        list << QVariantMap { { u"folder"_s, name }, { u"file"_s, mark["file"_L1].toString() }, { u"removable"_s, removable(name) } };
    }
    return list;
}

QVariantList Protons::follows(const Family &family) const
{
    QVariantList list;
    const QString tools = toolsFolder();
    if (tools.isEmpty())
        return list;
    for (const QString &name : QDir(tools).entryList({ followedFolder(family.id, {}, u"standard"_s) + u'*' }, QDir::Dirs | QDir::NoSymLinks, QDir::Name)) {
        const QJsonObject mark = QJsonDocument::fromJson(content(tools + u'/' + name + u'/' + markFile)).object();
        const QString channel = mark["channel"_L1].toString();
        const QString build = mark["build"_L1].toString();
        if (mark["family"_L1].toString() != family.id || name != followedFolder(family.id, channel, build))
            continue;
        const QVariantMap newest = latest(family, channel, build);
        list << QVariantMap { { u"folder"_s, name }, { u"channel"_s, channel }, { u"build"_s, build }, { u"version"_s, mark["version"_L1].toString() }, { u"removable"_s, removable(name) },
            { u"late"_s, !newest.isEmpty() && newest[u"file"_s] != mark["file"_L1].toString() } };
    }
    return list;
}

QVariantList Protons::families() const
{
    QVariantList list;
    for (const Family &family : m_families) {
        QVariantList mine = own(family);
        QVariantList versions = family.versions;
        // Older archives have a folder without the name of the processor.
        for (QVariant &version : versions) {
            QVariantMap map = version.toMap();
            QVariantList builds = map[u"builds"_s].toList();
            for (QVariant &one : builds) {
                QVariantMap file = one.toMap();
                const QString name = file[u"file"_s].toString();
                QString plain = stem(name);
                if (plain.endsWith("-x86_64"_L1))
                    plain.chop(7);
                for (qsizetype i = 0; i < mine.size(); ++i) {
                    const QVariantMap here = mine[i].toMap();
                    const QString known = here[u"file"_s].toString();
                    const QString folder = here[u"folder"_s].toString();
                    if (known.isEmpty() ? folder == stem(name) || folder == plain : known == name) {
                        file[u"folder"_s] = folder;
                        file[u"removable"_s] = here[u"removable"_s];
                        mine.removeAt(i);
                        break;
                    }
                }
                one = file;
            }
            map[u"builds"_s] = builds;
            map.remove(u"notes"_s); // long, and read one at a time
            version = map;
        }
        // "own": the ones that are not in the list anymore, or that another application installed.
        list << QVariantMap { { u"id"_s, family.id }, { u"place"_s, family.place }, { u"page"_s, family.page }, { u"state"_s, family.state }, { u"versions"_s, versions }, { u"follows"_s, follows(family) }, { u"own"_s, mine } };
    }
    return list;
}

// ---- Versions ---- //

QVariantList Protons::read(const Family &family, const QByteArray &answer)
{
    QVariantList versions;
    static const QRegularExpression warned(u"\\bbugged\\b|\\bbroken\\b|do not use|don't use"_s, QRegularExpression::CaseInsensitiveOption);
    for (const QJsonValue &release : QJsonDocument::fromJson(answer).array()) {
        if (release["draft"_L1].toBool())
            continue;
        QMap<QString, QVariantMap> builds;
        QHash<QString, QString> sums;
        const QJsonArray assets = release["assets"_L1].toArray();
        for (const QJsonValue &asset : assets) {
            const QString name = asset["name"_L1].toString();
            const QString url = asset["browser_download_url"_L1].toString();
            // Only the files of the project itself.
            if (name.contains(u'/') || !url.startsWith(family.downloads))
                continue;
            static const QRegularExpression sum(u"\\.(sha256|sha512)(sum)?$"_s);
            if (sum.match(name).hasMatch()) {
                sums[stem(QString(name).remove(sum))] = url;
                continue;
            }
            const QString kind = build(name);
            if (kind.isEmpty() || builds.contains(kind))
                continue;
            const QString digest = asset["digest"_L1].toString();
            builds[kind] = { { u"build"_s, kind }, { u"file"_s, name }, { u"url"_s, url }, { u"size"_s, asset["size"_L1].toDouble() },
                { u"digest"_s, digest.startsWith("sha256:"_L1) ? digest.mid(7) : QString() } };
        }
        if (builds.isEmpty())
            continue;
        QVariantList files;
        for (const QString &kind : { u"standard"_s, u"v2"_s, u"v3"_s, u"v4"_s, u"wow64"_s })
            if (builds.contains(kind)) {
                QVariantMap file = builds[kind];
                const QString name = stem(file[u"file"_s].toString());
                file[u"sum"_s] = sums.value(name);
                files << file;
            }
        const QString tag = release["tag_name"_L1].toString();
        versions << QVariantMap { { u"tag"_s, tag }, { u"name"_s, QString(tag).remove(family.strip) }, { u"date"_s, QDateTime::fromString(release["published_at"_L1].toString(), Qt::ISODate) },
            { u"preview"_s, release["prerelease"_L1].toBool() }, { u"warned"_s, warned.match(release["name"_L1].toString()).hasMatch() }, { u"builds"_s, files }, { u"notes"_s, release["body"_L1].toString().left(40000) } };
    }
    std::ranges::stable_sort(versions, [](const QVariant &one, const QVariant &other) { return one.toMap()[u"date"_s].toDateTime() > other.toMap()[u"date"_s].toDateTime(); });
    return versions;
}

QVariantMap Protons::latest(const Family &family, const QString &channel, const QString &build)
{
    for (const QVariant &one : family.versions) {
        const QVariantMap version = one.toMap();
        if (version[u"preview"_s].toBool() != (channel == "nightly"_L1) || version[u"warned"_s].toBool())
            continue;
        for (const QVariant &file : version[u"builds"_s].toList())
            if (QVariantMap found = file.toMap(); found[u"build"_s] == build) {
                found[u"version"_s] = version[u"name"_s];
                return found;
            }
    }
    return {};
}

QString Protons::notes(const QString &id, const QString &tag) const
{
    for (const Family &family : m_families)
        for (const QVariant &version : family.id == id ? family.versions : QVariantList())
            if (const QVariantMap map = version.toMap(); map[u"tag"_s] == tag)
                return plainMarkdown(map[u"notes"_s].toString());
    return {};
}

void Protons::load(const QStringList &places, bool again)
{
    for (Family &family : m_families)
        if (places.contains(family.place) && family.state != "loading"_L1 && (again || family.state != "ready"_L1))
            fetch(&family);
    emit changed();
    renew();
}

void Protons::fetch(Family *family, int seconds)
{
    // GitHub answers 60 times an hour without an account.
    const QString cache = cacheFile(family->id);
    const QFileInfo kept(cache);
    if (kept.exists() && kept.lastModified().secsTo(QDateTime::currentDateTime()) < seconds) {
        family->versions = read(*family, content(cache));
        if (!family->versions.isEmpty()) {
            family->state = u"ready"_s;
            return;
        }
    }
    family->state = u"loading"_s;
    QNetworkReply *reply = m_network.get(request(family->releases));
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received) {
        if (received > 64 << 20)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, id = family->id, cache] {
        reply->deleteLater();
        Family &family = *std::ranges::find(m_families, id, &Family::id);
        const QByteArray answer = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
        const QVariantList versions = read(family, answer);
        if (!versions.isEmpty()) {
            QSaveFile file(cache);
            if (QDir().mkpath(QFileInfo(cache).path()) && file.open(QIODevice::WriteOnly) && file.write(answer) == answer.size())
                file.commit();
        }
        // The list of before is better than nothing.
        family.versions = versions.isEmpty() ? read(family, content(cache)) : versions;
        family.state = versions.isEmpty() ? u"offline"_s : u"ready"_s;
        emit changed();
        renew();
    });
}

// ---- Always the Latest ---- //

void Protons::follow(const QString &id, const QString &channel, const QString &build)
{
    const auto family = std::ranges::find(m_families, id, &Family::id);
    if (busy() || family == m_families.end())
        return;
    const QVariantMap wanted = latest(*family, channel, build);
    if (!wanted.isEmpty())
        start(id, wanted, { { u"channel"_s, channel }, { u"build"_s, build }, { u"folder"_s, followedFolder(id, channel, build) }, { u"version"_s, wanted[u"version"_s] } });
}

void Protons::refresh()
{
    m_checking = true;
    share();
    m_tried.clear();
    for (Family &family : m_families)
        if (family.state != "loading"_L1 && !follows(family).isEmpty())
            fetch(&family, 300);
    emit changed();
    renew();
}

// One after the other.
void Protons::renew()
{
    if (!m_checking || busy())
        return;
    for (const Family &family : std::as_const(m_families)) {
        if (family.state != "ready"_L1)
            continue;
        for (const QVariant &one : follows(family)) {
            const QVariantMap followed = one.toMap();
            const QString folder = followed[u"folder"_s].toString();
            if (!followed[u"late"_s].toBool() || m_tried.contains(folder) || used(folder))
                continue;
            m_tried << folder;
            follow(family.id, followed[u"channel"_s].toString(), followed[u"build"_s].toString());
            return;
        }
    }
}

// A game started with this Proton has a path in its folder among the words of one of its processes, or runs its Wine.
// Only the name of the folder: TwintailLauncher has it under another path.
bool Protons::used(const QString &folder)
{
    const QByteArray path = QFile::encodeName(u'/' + folder + u'/');
    for (const QString &process : QDir(u"/proc"_s).entryList({ u"[0-9]*"_s }, QDir::Dirs))
        if (QFile::encodeName(QFile::symLinkTarget(u"/proc/"_s + process + u"/exe"_s)).contains(path)
            || std::ranges::any_of(content(u"/proc/"_s + process + u"/cmdline"_s).split('\0'), [&](const QByteArray &word) { return word.startsWith('/') && word.contains(path); }))
            return true;
    return false;
}

// The name that Steam keeps for each game, and the one that it shows.
bool Protons::settle(const QString &folder) const
{
    const auto family = std::ranges::find(m_families, m_owner, &Family::id);
    const QString channel = m_followed[u"channel"_s].toString();
    const QString build = m_followed[u"build"_s].toString();
    const QString shown = family->name + u" Latest"_s + (channel == "nightly"_L1 ? u" Nightly"_s : QString()) + (build == "standard"_L1 ? QString() : u' ' + build);
    const QString path = folder + u'/' + toolFile;
    QString text = QString::fromUtf8(content(path));
    const QRegularExpressionMatch name = toolName().match(text);
    if (!name.hasMatch())
        return false;
    text.replace(name.capturedStart(1), name.capturedLength(1), m_followed[u"folder"_s].toString());
    static const QRegularExpression display(u"(\"display_name\"\\s*\")[^\"]*\""_s);
    text.replace(display, u"\\1"_s + shown + u'"');
    QSaveFile file(path);
    const QByteArray data = text.toUtf8();
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

// ---- Install ---- //

void Protons::install(const QString &id, const QString &name)
{
    if (busy())
        return;
    const auto family = std::ranges::find(m_families, id, &Family::id);
    if (family == m_families.end())
        return;
    QVariantMap wanted;
    for (const QVariant &version : std::as_const(family->versions))
        for (const QVariant &one : version.toMap()[u"builds"_s].toList())
            if (one.toMap()[u"file"_s] == name)
                wanted = one.toMap();
    if (!wanted.isEmpty())
        start(id, wanted, {});
}

void Protons::start(const QString &id, const QVariantMap &wanted, const QVariantMap &followed)
{
    clean();
    m_owner = id;
    m_followed = followed;
    m_renewing = !followed.isEmpty() && QFileInfo::exists(toolsFolder() + u'/' + followed[u"folder"_s].toString());
    m_file = wanted[u"file"_s].toString();
    m_url = QUrl(wanted[u"url"_s].toString());
    m_size = wanted[u"size"_s].toLongLong();
    m_expected = wanted[u"digest"_s].toString().toLatin1().toLower();
    m_progress = 0;
    emit progressChanged();
    const QString tools = toolsFolder();
    if (tools.isEmpty()) {
        setState(u"failed"_s, u"steam"_s);
        return;
    }
    // In the same disk as the result, so the end is only a new name. What a crash left there goes away.
    QDir().mkpath(tools);
    for (const QString &old : QDir(tools).entryList({ u".nihility-new-*"_s }, QDir::Dirs | QDir::Hidden))
        removeFolder(tools + u'/' + old);
    m_work = std::make_unique<QTemporaryDir>(tools + u"/.nihility-new-XXXXXX"_s);
    if (!m_work->isValid()) {
        setState(u"failed"_s, u"write"_s);
        return;
    }
    // Unpacked, a Proton is about four times its archive.
    if (QStorageInfo(tools).bytesAvailable() < m_size * 5) {
        setState(u"failed"_s, u"space"_s);
        return;
    }
    m_hash = std::make_unique<QCryptographicHash>(QCryptographicHash::Sha256);
    setState(u"downloading"_s);
    if (const QString sum = wanted[u"sum"_s].toString(); m_expected.isEmpty() && !sum.isEmpty())
        check(sum);
    else
        download();
}

// Without the sum of the server, the one that the author puts next to the file.
void Protons::check(const QString &sumFile)
{
    m_reply = m_network.get(request(QUrl(sumFile)));
    connect(m_reply, &QNetworkReply::finished, this, [this, sumFile, reply = m_reply] {
        reply->deleteLater();
        if (m_reply != reply)
            return;
        m_reply = nullptr;
        const QByteArray sum = reply->read(4096).simplified().split(' ').first().toLower();
        const bool large = sumFile.contains(".sha512"_L1);
        if (reply->error() != QNetworkReply::NoError || sum.size() != (large ? 128 : 64)) {
            setState(u"failed"_s, u"network"_s);
            return;
        }
        m_expected = sum;
        if (large)
            m_hash = std::make_unique<QCryptographicHash>(QCryptographicHash::Sha512);
        download();
    });
}

void Protons::download()
{
    m_output.setFileName(m_work->filePath(u"archive"_s));
    if (!m_output.open(QIODevice::WriteOnly)) {
        setState(u"failed"_s, u"write"_s);
        return;
    }
    m_reply = m_network.get(request(m_url));
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        if (m_reply != reply)
            return;
        const QByteArray data = reply->readAll();
        m_hash->addData(data);
        if (m_output.write(data) != data.size()) {
            setState(u"failed"_s, u"write"_s);
            return;
        }
        const double progress = m_size > 0 ? std::min(1.0, double(m_output.pos()) / double(m_size)) : 0;
        if (m_size > 0 && m_output.pos() > m_size) {
            setState(u"failed"_s, u"damaged"_s);
            return;
        }
        // Not at each piece: the window has other things to draw.
        if (progress - m_progress > 0.002 || progress >= 1) {
            m_progress = progress;
            emit progressChanged();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (m_reply != reply)
            return;
        m_reply = nullptr;
        if (reply->error() != QNetworkReply::NoError) {
            setState(u"failed"_s, u"network"_s);
            return;
        }
        const qint64 written = m_output.pos();
        if (!m_output.flush() || m_output.error() != QFileDevice::NoError) {
            setState(u"failed"_s, u"write"_s);
            return;
        }
        m_output.close();
        if ((m_size > 0 && written != m_size) || (!m_expected.isEmpty() && m_hash->result().toHex() != m_expected)) {
            setState(u"failed"_s, u"damaged"_s);
            return;
        }
        unpack();
    });
}

void Protons::unpack()
{
    setState(u"unpacking"_s);
    const QString folder = m_work->filePath(u"files"_s);
    QDir().mkpath(folder);
    m_process = new QProcess(this);
    QProcess *process = m_process;
    process->setStandardOutputFile(QProcess::nullDevice());
    process->setStandardErrorFile(QProcess::nullDevice());
    const auto finish = [this, process](bool good) {
        process->deleteLater();
        if (m_process != process)
            return;
        m_process = nullptr;
        if (good)
            place();
        else
            setState(u"failed"_s, u"unpack"_s);
    };
    connect(process, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) { finish(status == QProcess::NormalExit && code == 0); });
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false);
    });
    process->start(u"tar"_s, { u"-xf"_s, m_output.fileName(), u"-C"_s, folder, u"--no-same-owner"_s });
}

void Protons::place()
{
    const QDir files(m_work->filePath(u"files"_s));
    const QStringList found = files.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    QString name = found.size() == 1 ? found.first() : QString();
    const QString fresh = files.filePath(name);
    if (name.isEmpty() || name.startsWith(u'.') || !QFileInfo::exists(fresh + u'/' + toolFile) || !QFileInfo::exists(fresh + u"/proton"_s)) {
        setState(u"failed"_s, u"unpack"_s);
        return;
    }
    QJsonObject marks { { u"family"_s, m_owner }, { u"file"_s, m_file } };
    if (!m_followed.isEmpty()) {
        if (!settle(fresh)) {
            setState(u"failed"_s, u"unpack"_s);
            return;
        }
        name = m_followed[u"folder"_s].toString();
        for (const QString &key : { u"channel"_s, u"build"_s, u"version"_s })
            marks[key] = m_followed[key].toString();
        // A game can have started during the download.
        if (used(name)) {
            setState(u"failed"_s, u"used"_s);
            return;
        }
    }
    QFile mark(fresh + u'/' + markFile);
    if (mark.open(QIODevice::WriteOnly))
        mark.write(QJsonDocument(marks).toJson(QJsonDocument::Compact));
    mark.close();

    // The same one again: the old folder only leaves once the new one is there.
    const QString target = toolsFolder() + u'/' + name;
    const QString old = m_work->filePath(u"old"_s);
    const bool replaced = QFileInfo::exists(target);
    if ((replaced && (!removable(name) || !QDir().rename(target, old)))) {
        setState(u"failed"_s, u"write"_s);
        return;
    }
    if (!QDir().rename(fresh, target)) {
        if (replaced)
            QDir().rename(old, target);
        setState(u"failed"_s, u"write"_s);
        return;
    }
    share();
    setState(u"done"_s);
    emit changed();
}

void Protons::cancel()
{
    if (busy())
        setState(u"idle"_s);
}

void Protons::acknowledge()
{
    if (!busy())
        setState(u"idle"_s);
}

// Every end goes through here, so nothing stays half done.
void Protons::setState(const QString &state, const QString &problem)
{
    m_state = state;
    m_problem = problem;
    if (!busy())
        clean();
    emit stateChanged();
    if (m_state != "idle"_L1 && !busy())
        QMetaObject::invokeMethod(this, &Protons::renew, Qt::QueuedConnection);
}

void Protons::clean()
{
    if (QNetworkReply *reply = m_reply) {
        m_reply = nullptr;
        reply->abort();
    }
    if (QProcess *process = m_process) {
        m_process = nullptr;
        process->kill();
        process->waitForFinished(3000);
        process->deleteLater();
    }
    m_output.close();
    if (m_work) {
        removeFolder(m_work->path());
        m_work.reset();
    }
}

// ---- Remove ---- //

int Protons::users(const QString &folder) const
{
    // Steam writes the name that the Proton gives itself, usually the one of its folder.
    const QString text = QString::fromUtf8(content(toolsFolder() + u'/' + folder + u'/' + toolFile));
    const QString inside = toolName().match(text).captured(1);
    const QString name = inside.isEmpty() ? folder : inside;
    const QString settings = QString::fromUtf8(content(steamFolder() + u"/config/config.vdf"_s));
    const qsizetype start = settings.indexOf("\"CompatToolMapping\""_L1);
    if (start < 0)
        return 0;
    static const QRegularExpression game(u"\"(\\d+)\"\\s*\\{\\s*\"name\"\\s*\"([^\"]*)\""_s);
    int count = 0;
    for (auto it = game.globalMatch(settings, start); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        count += match.captured(1) != "0"_L1 && match.captured(2) == name;
    }
    return count;
}

void Protons::remove(const QString &folder)
{
    if (busy() || !removable(folder))
        return;
    // Hidden first, so Steam and the list never see a half of it. Thousands of files take a while to delete.
    const QString hidden = toolsFolder() + u"/.nihility-new-"_s + folder;
    if (!QDir().rename(toolsFolder() + u'/' + folder, hidden))
        return;
    share();
    QThreadPool::globalInstance()->start([hidden] { removeFolder(hidden); });
    emit changed();
}
