#include "appimages.h"
#include "desktop.h"
#include "trial.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace {

QString appsFolder()
{
    return AppImages::folder();
}

QString menuFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
}

QString menuFile(const QString &id)
{
    return menuFolder() + u"/nihility-center-"_s + id + u".desktop"_s;
}

bool validId(const QString &id)
{
    static const QRegularExpression pattern(u"^[a-z0-9]+(-[a-z0-9]+)*$"_s);
    return pattern.match(id).hasMatch();
}

QString makeId(const QString &name)
{
    static const QRegularExpression other(u"[^a-z0-9]+"_s);
    QString id = name.normalized(QString::NormalizationForm_D).toLower();
    id.replace(QRegularExpression(u"\\p{M}"_s), QString()).replace(other, u"-"_s);
    while (id.startsWith(u'-'))
        id.remove(0, 1);
    id.truncate(60);
    while (id.endsWith(u'-'))
        id.chop(1);
    return id;
}

// Empty when the first bytes are the ones of an AppImage for this processor.
QString checkHeader(const QByteArray &head)
{
    if (head.size() < 20 || !head.startsWith("\x7f" "ELF") || head.mid(8, 2) != "AI" || (head[10] != 1 && head[10] != 2))
        return u"not-appimage"_s;
    const int machine = quint8(head[18]) | quint8(head[19]) << 8;
    const int wanted = QSysInfo::currentCpuArchitecture() == "arm64"_L1 ? 0xb7 : 0x3e;
    return machine == wanted ? QString() : u"processor"_s;
}

// The program that was started from this folder can still read files in it.
bool running(const QString &folder)
{
    for (const QString &id : QDir(u"/proc"_s).entryList(QDir::Dirs))
        if (QFile line(u"/proc/"_s + id + u"/cmdline"_s); id[0].isDigit() && line.open(QIODevice::ReadOnly) && line.readAll().contains(QFile::encodeName(folder)))
            return true;
    return false;
}

QDateTime started()
{
    QFile file(u"/proc/uptime"_s);
    return QDateTime::currentDateTime().addSecs(file.open(QIODevice::ReadOnly) ? -qint64(file.readAll().split(' ').first().toDouble()) : 0);
}

// The options of a command in a menu entry, without the program. "env NAME=value program %U" also gives its variables.
std::pair<QString, QString> options(QString command)
{
    static const QRegularExpression word(u"^\\s*(\"[^\"]*\"|\\S+)\\s*"_s);
    static const QRegularExpression variable(u"^\"?[A-Za-z_]\\w*="_s);
    QString variables;
    const auto next = [&command] { return word.match(command).captured(1); };
    if (next().section(u'/', -1) == "env"_L1) {
        command.remove(word);
        for (QString one = next(); one.startsWith(u'-') || one.contains(variable); one = next()) {
            command.remove(word);
            if (!one.startsWith(u'-'))
                variables += one + u' ';
            else if (one == "-u"_L1 || one == "-C"_L1)
                command.remove(word);
        }
    }
    return { variables, command.remove(word) };
}

QString quoted(QString path)
{
    for (const QChar special : { u'\\', u'"', u'`', u'$' })
        path.replace(special, u'\\' + QString(special));
    // The file format reads the backslashes a first time.
    return u'"' + path.replace(u'\\', u"\\\\"_s).replace(u'%', u"%%"_s) + u'"';
}

// The picture is a link, or a file with the name written in the .desktop file.
QString findIcon(const QString &folder, const QString &name)
{
    const QString root = QFileInfo(folder).canonicalFilePath() + u'/';
    QStringList names { u".DirIcon"_s };
    if (!name.isEmpty() && !name.contains(u'/'))
        names = { name + u".svg"_s, name + u".png"_s, u".DirIcon"_s, u"usr/share/icons/hicolor/512x512/apps/"_s + name + u".png"_s,
            u"usr/share/icons/hicolor/256x256/apps/"_s + name + u".png"_s, u"usr/share/icons/hicolor/scalable/apps/"_s + name + u".svg"_s };
    for (const QString &item : std::as_const(names)) {
        const QString path = QFileInfo(folder + u'/' + item).canonicalFilePath();
        if (path.startsWith(root) && QFileInfo(path).isFile())
            return path;
    }
    return {};
}

} // namespace

QString AppImages::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/nihility-center/appimages"_s;
}

AppImages::AppImages(Store *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
    m_network.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    connect(store, &Store::stateChanged, this, [this] {
        if (m_unsaved)
            record();
    });
    connect(store, &Store::changed, this, &AppImages::reload);
}

AppImages::~AppImages()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(2000);
    }
    if (m_work)
        removeFolder(m_work->path());
}

bool AppImages::available() const
{
    return !QStandardPaths::findExecutable(u"appimage-run"_s).isEmpty();
}

void AppImages::start()
{
    const QDir folder(appsFolder());
    // Another application of the family can be at work: its number is in the name.
    for (const QString &name : folder.entryList({ u".new-*"_s }, QDir::Dirs | QDir::Hidden))
        if (const QString id = name.section(u'-', 1, 1); id.toLongLong() <= 0 || !QFileInfo::exists(u"/proc/"_s + id))
            removeFolder(folder.filePath(name));
    // Kept because they were running: not after a restart of the computer.
    for (const QFileInfo &old : folder.entryInfoList({ u".old-*"_s }, QDir::Dirs | QDir::Hidden))
        if (old.metadataChangeTime() < started())
            removeFolder(old.filePath());
    reload();
}

// ---- List ---- //

// The installed ones, then the ones that the configuration remembers but that are not here, on a new computer.
void AppImages::reload()
{
    if (m_unsaved)
        return;
    QVariantList items;
    QSet<QString> found;
    const QDir folder(appsFolder());
    for (const QString &id : folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QFile file(folder.filePath(id + u"/info.json"_s));
        if (!validId(id) || !file.open(QIODevice::ReadOnly))
            continue;
        QVariantMap item = QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
        const QString icon = item[u"icon"_s].toString();
        item[u"icon"_s] = icon.isEmpty() ? QString() : QUrl::fromLocalFile(folder.filePath(id + u'/' + icon)).toString();
        item[u"id"_s] = id;
        item[u"missing"_s] = false;
        items.append(item);
        found.insert(id);
    }
    for (const QJsonValue &value : m_store->extra(u"appimages"_s)) {
        const QString id = value["id"_L1].toString();
        if (!validId(id) || found.contains(id))
            continue;
        QVariantMap item = value.toObject().toVariantMap();
        item[u"missing"_s] = true;
        item[u"problem"_s] = m_problems.value(id);
        items.append(item);
    }
    if (items == m_items)
        return;
    m_items = items;
    emit changed();
}

// During a rebuild, of this application or another one, the list must not move: it is written just after.
void AppImages::record()
{
    const bool occupied = m_store->occupied();
    m_unsaved = m_store->busy() || occupied;
    if (occupied)
        QTimer::singleShot(3000, this, [this] {
            if (m_unsaved)
                record();
        });
    if (m_unsaved)
        return;
    QJsonArray list;
    for (const QVariant &value : std::as_const(m_items)) {
        const QVariantMap item = value.toMap();
        QJsonObject entry { { u"id"_s, item[u"id"_s].toString() }, { u"name"_s, item[u"name"_s].toString() } };
        for (const QString &part : { u"version"_s, u"link"_s, u"file"_s, u"sha256"_s })
            if (const QString text = item[part].toString(); !text.isEmpty())
                entry.insert(part, text);
        list.append(entry);
    }
    m_store->setExtra(u"appimages"_s, list);
}

QVariantMap AppImages::item(const QString &id) const
{
    for (const QVariant &value : m_items)
        if (const QVariantMap item = value.toMap(); item[u"id"_s] == id)
            return item;
    return {};
}

// ---- Install ---- //

bool AppImages::prepare(const QString &subject, const QString &link)
{
    if (busy())
        return false;
    m_subject = subject;
    m_link = link;
    m_progress = -1;
    m_exact.clear();
    m_id.clear();
    m_expected.clear();
    m_current.clear();
    m_sum.clear();
    m_hash.reset();
    m_restoring = false;
    if (!available()) {
        fail(u"no-support"_s);
        return false;
    }
    QDir().mkpath(appsFolder());
    m_work = std::make_unique<QTemporaryDir>(appsFolder() + u"/.new-"_s + QString::number(QCoreApplication::applicationPid()) + u"-XXXXXX"_s);
    if (!m_work->isValid()) {
        fail(u"write"_s);
        return false;
    }
    return true;
}

void AppImages::addFile(const QUrl &file)
{
    const QString path = file.toLocalFile();
    if (!prepare(QFileInfo(path).fileName(), {}))
        return;
    QFile source(path);
    if (!source.open(QIODevice::ReadOnly)) {
        fail(u"read"_s);
        return;
    }
    if (const QString problem = checkHeader(source.read(20)); !problem.isEmpty()) {
        fail(problem);
        return;
    }
    unpack(path);
}

void AppImages::addLink(const QString &text)
{
    QString address = text.trimmed();
    if (address.isEmpty())
        return;
    if (!address.contains("://"_L1))
        address.prepend("https://"_L1);
    const QUrl url(address, QUrl::StrictMode);
    if (!prepare(url.fileName().isEmpty() ? url.host() : url.fileName(), address))
        return;
    begin(address);
}

void AppImages::begin(const QString &link)
{
    const QUrl url(link, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || url.scheme() != "https"_L1) {
        fail(url.scheme() == "http"_L1 ? u"not-secure"_s : u"address"_s);
        return;
    }
    setState(u"downloading"_s);
    // Any page of a GitHub project works, except the link of a file.
    static const QRegularExpression project(u"^/[^/]+/[^/]+(?!/(releases/download|releases/latest/download|raw|suites)/)(/.*)?$"_s);
    if ((url.host() == "github.com"_L1 || url.host() == "www.github.com"_L1) && project.match(url.path()).hasMatch())
        findRelease(url);
    else
        download(url);
}

// The page of a GitHub project: takes the AppImage of its last version.
// Some projects only publish test versions, so all of them are read when the last one has nothing.
void AppImages::findRelease(const QUrl &page, bool all)
{
    const QStringList parts = page.path().split(u'/', Qt::SkipEmptyParts);
    QString project = parts[1];
    if (project.endsWith(".git"_L1))
        project.chop(4);
    if (m_id.isEmpty())
        m_subject = project;
    const QString version = all ? u"?per_page=20"_s : parts.value(3) == "tag"_L1 ? u"/tags/"_s + parts.value(4) : u"/latest"_s;
    QNetworkRequest request(QUrl(u"https://api.github.com/repos/"_s + parts[0] + u'/' + project + u"/releases"_s + version));
    request.setTransferTimeout(30000);
    request.setHeader(QNetworkRequest::UserAgentHeader, u"nihility-center"_s);
    m_reply = m_network.get(request);
    connect(m_reply, &QNetworkReply::finished, this, [this, page, all, reply = m_reply.data()] {
        reply->deleteLater();
        if (reply != m_reply)
            return;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code == 403 || code == 429)
            fail(u"github"_s);
        else if (reply->error() != QNetworkReply::NoError && code != 404)
            fail(u"network"_s);
        else
            readRelease(page, QJsonDocument::fromJson(reply->readAll()), all);
    });
}

void AppImages::readRelease(const QUrl &page, const QJsonDocument &answer, bool all)
{
    static const QRegularExpression arm(u"arm(64|v[0-9]|hf|el)|aarch|[-_.]arm[-_.]"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression other(u"i[36]86|ia32|riscv"_s, QRegularExpression::CaseInsensitiveOption);
    const bool wantsArm = QSysInfo::currentCpuArchitecture() == "arm64"_L1;
    QJsonObject best;
    for (const QJsonValue &release : answer.isArray() ? answer.array() : QJsonArray { answer.object() }) {
        for (const QJsonValue &asset : release["assets"_L1].toArray()) {
            const QString name = asset["name"_L1].toString();
            if (!name.endsWith(".appimage"_L1, Qt::CaseInsensitive) || arm.match(name).hasMatch() != wantsArm || other.match(name).hasMatch())
                continue;
            if (best.isEmpty() || !release["prerelease"_L1].toBool())
                best = asset.toObject();
            break;
        }
        if (!best.isEmpty() && !release["prerelease"_L1].toBool())
            break;
    }
    if (best.isEmpty()) {
        if (all || page.path().contains("/releases/tag/"_L1))
            fail(u"no-release"_s);
        else
            findRelease(page, true);
        return;
    }
    // GitHub gives the hash: an update that changes nothing is not even downloaded.
    const QString digest = best["digest"_L1].toString();
    if (digest.startsWith("sha256:"_L1))
        m_expected = digest.mid(7).toLower();
    if (!m_expected.isEmpty() && m_expected == m_current) {
        clean();
        setState(u"current"_s);
        return;
    }
    download(QUrl(best["browser_download_url"_L1].toString()));
}

void AppImages::download(const QUrl &url)
{
    m_exact = url.toString(QUrl::FullyEncoded);
    m_file.setFileName(m_work->filePath(u"download"_s));
    if (!m_file.open(QIODevice::WriteOnly)) {
        fail(u"write"_s);
        return;
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, u"nihility-center"_s);
    request.setTransferTimeout(30000);
    m_reply = m_network.get(request);
    QNetworkReply *reply = m_reply;
    // Written as it comes, never kept in memory.
    reply->setReadBufferSize(4 << 20);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        // The page of an error is not the file, "finished" explains it.
        if (reply != m_reply || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() >= 400) {
            reply->readAll();
            return;
        }
        if (m_file.size() == 0) {
            if (reply->bytesAvailable() < 20)
                return;
            if (const QString problem = checkHeader(reply->peek(20)); !problem.isEmpty()) {
                fail(problem);
                return;
            }
            // Room for the file and for its content.
            if (reply->header(QNetworkRequest::ContentLengthHeader).toLongLong() * 5 > QStorageInfo(m_work->path()).bytesAvailable()) {
                fail(u"space"_s);
                return;
            }
        }
        const QByteArray data = reply->readAll();
        m_hash.addData(data);
        if (m_file.write(data) != data.size() || !m_file.flush())
            fail(u"write"_s);
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, reply](qint64 received, qint64 total) {
        if (reply == m_reply && total > 0)
            setProgress(double(received) / double(total));
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply != m_reply)
            return;
        m_reply = nullptr;
        if (reply->error() != QNetworkReply::NoError) {
            fail(reply->error() == QNetworkReply::ContentNotFoundError ? u"not-found"_s : u"network"_s);
            return;
        }
        const QByteArray rest = reply->readAll();
        m_hash.addData(rest);
        m_file.write(rest);
        m_file.close();
        m_sum = QString::fromLatin1(m_hash.result().toHex());
        QFile file(m_file.fileName());
        const QString problem = file.open(QIODevice::ReadOnly) ? checkHeader(file.read(20)) : u"read"_s;
        if (!problem.isEmpty()) {
            fail(problem);
        } else if (!m_expected.isEmpty() && m_sum != m_expected) {
            fail(m_restoring ? u"changed"_s : u"unpack"_s);
        } else if (m_sum == m_current) {
            clean();
            setState(u"current"_s);
        } else {
            unpack(m_file.fileName());
        }
    });
}

// Unpacked once and for all: it starts faster, and the big file is not kept twice.
void AppImages::unpack(const QString &file)
{
    setProgress(-1);
    setState(u"installing"_s);
    m_process = new QProcess(this);
    m_process->setStandardOutputFile(QProcess::nullDevice());
    m_process->setStandardErrorFile(QProcess::nullDevice());
    connect(m_process, &QProcess::finished, this, [this, process = m_process.data()] {
        process->deleteLater();
        if (process != m_process)
            return;
        m_process = nullptr;
        if (process->exitCode() == 0 && QFileInfo::exists(m_work->filePath(u"app/AppRun"_s)))
            place();
        else
            fail(QStorageInfo(m_work->path()).bytesAvailable() < (100 << 20) ? u"space"_s : u"unpack"_s);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, process = m_process.data()](QProcess::ProcessError error) {
        if (process == m_process && error == QProcess::FailedToStart) {
            process->deleteLater();
            m_process = nullptr;
            fail(u"no-support"_s);
        }
    });
    m_process->start(u"appimage-run"_s, { u"-x"_s, m_work->filePath(u"app"_s), file });
}

// Everything is ready in the work folder: gives it its final name and adds it to the menu.
void AppImages::place()
{
    const QString app = m_work->filePath(u"app"_s);
    const QStringList found = QDir(app).entryList({ u"*.desktop"_s }, QDir::Files | QDir::Hidden, QDir::Name);
    const QMap<QString, QString> desktop = found.isEmpty() ? QMap<QString, QString>() : readDesktop(app + u'/' + found.first());

    static const QRegularExpression ending(u"([-_. ](x86_64|x64|amd64|aarch64|arm64|linux|v?[0-9][0-9.]*))*\\.appimage$"_s, QRegularExpression::CaseInsensitiveOption);
    QString name = desktop.value(u"Name"_s);
    if (name.isEmpty())
        name = QString(m_subject).remove(ending);
    QString id = m_id;
    // A name without a Latin letter gives nothing.
    for (const QString &other : { name, found.isEmpty() ? QString() : QFileInfo(found.first()).completeBaseName().section(u'.', -1), QString(m_subject).remove(ending), u"app-"_s + QString::fromLatin1(QCryptographicHash::hash((name + m_subject).toUtf8(), QCryptographicHash::Sha256).toHex().first(12)) })
        if (id.isEmpty()) {
            id = makeId(other);
            // "app.desktop" can be in two different ones.
            if (const QString owner = item(id)[u"name"_s].toString(); other != name && !owner.isEmpty() && owner != name)
                id.clear();
        }
    if (!validId(id)) {
        fail(u"unpack"_s);
        return;
    }

    QString icon;
    if (const QString picture = findIcon(app, desktop.value(u"Icon"_s)); !picture.isEmpty()) {
        const QString type = QMimeDatabase().mimeTypeForFile(picture, QMimeDatabase::MatchContent).name();
        icon = type.contains("svg"_L1) || type.contains("xml"_L1) ? u"icon.svg"_s : u"icon.png"_s;
        if (!QFile::copy(picture, m_work->filePath(icon)))
            icon.clear();
    }
    const QJsonObject info { { u"name"_s, name }, { u"summary"_s, desktop.value(u"Comment"_s) },
        { u"version"_s, desktop.value(u"X-AppImage-Version"_s) }, { u"link"_s, m_link },
        { u"file"_s, m_exact }, { u"sha256"_s, m_sum }, { u"icon"_s, icon } };
    QFile infoFile(m_work->filePath(u"info.json"_s));
    if (!infoFile.open(QIODevice::WriteOnly) || infoFile.write(QJsonDocument(info).toJson()) < 0) {
        fail(u"write"_s);
        return;
    }
    infoFile.close();
    QFile::remove(m_work->filePath(u"download"_s));

    // The same application is replaced, so a newer file is an update.
    const QString home = appsFolder() + u'/' + id;
    const QString old = appsFolder() + u"/.old-"_s + id + u'-' + QString::number(QDateTime::currentMSecsSinceEpoch());
    const bool replaced = QFileInfo::exists(home) && QDir().rename(home, old);
    if (!QDir().rename(m_work->path(), home)) {
        if (replaced)
            QDir().rename(old, home);
        fail(u"write"_s);
        return;
    }
    m_work->setAutoRemove(false);
    m_work.reset();

    // ---- Menu ---- //
    static const QRegularExpression kept(u"^(Name|GenericName|Comment|Keywords)(\\[.*\\])?$|^(Categories|MimeType|StartupWMClass|StartupNotify|Terminal)$"_s);
    QStringList lines { u"[Desktop Entry]"_s, u"Type=Application"_s };
    for (auto it = desktop.begin(); it != desktop.end(); ++it)
        if (kept.match(it.key()).hasMatch())
            lines << it.key() + u'=' + it.value();
    if (!desktop.contains(u"Name"_s))
        lines << u"Name="_s + name;
    // The Qt plugins of the session would break the ones of the application.
    const auto [variables, words] = options(desktop.value(u"Exec"_s));
    lines << u"Exec=env -u QT_PLUGIN_PATH -u QML2_IMPORT_PATH "_s + variables + u"appimage-run -w "_s + quoted(home + u"/app"_s) + u" -- "_s + words;
    if (!icon.isEmpty())
        lines << u"Icon="_s + home + u'/' + icon;
    QDir().mkpath(menuFolder());
    QSaveFile menu(menuFile(id));
    if (!menu.open(QIODevice::WriteOnly) || menu.write((lines.join(u'\n') + u'\n').toUtf8()) < 0 || !menu.commit()) {
        removeFolder(home);
        if (replaced)
            QDir().rename(old, home);
        reload();
        fail(u"write"_s);
        return;
    }
    if (replaced && !running(home + u"/app"_s))
        removeFolder(old);
    QProcess::startDetached(u"update-desktop-database"_s, { u"-q"_s, menuFolder() });

    m_subject = name;
    m_unsaved = false;
    m_problems.remove(id);
    reload();
    record();
    setState(u"done"_s);
}

void AppImages::update(const QString &id)
{
    const QVariantMap app = item(id);
    const QString link = app[u"link"_s].toString();
    if (link.isEmpty() || !prepare(app[u"name"_s].toString(), link))
        return;
    m_id = id;
    if (!app[u"missing"_s].toBool())
        m_current = app[u"sha256"_s].toString();
    begin(link);
}

void AppImages::restore(const QString &id)
{
    const QVariantMap app = item(id);
    const QUrl file(app[u"file"_s].toString(), QUrl::StrictMode);
    const QString sum = app[u"sha256"_s].toString();
    if (!app[u"missing"_s].toBool() || sum.isEmpty() || !prepare(app[u"name"_s].toString(), app[u"link"_s].toString()))
        return;
    m_id = id;
    m_restoring = true;
    m_expected = sum;
    if (file.scheme() != "https"_L1 || file.host().isEmpty()) {
        fail(u"address"_s);
        return;
    }
    setState(u"downloading"_s);
    download(file);
}

void AppImages::restoreAll()
{
    if (m_restored || !available())
        return;
    m_restored = true;
    for (const QVariant &value : std::as_const(m_items))
        if (const QVariantMap app = value.toMap(); app[u"missing"_s].toBool() && !app[u"sha256"_s].toString().isEmpty())
            m_queue << app[u"id"_s].toString();
    restoreNext();
}

// From a shared list. Only what "restore" accepts: a secure address and the hash of its file.
void AppImages::add(const QVariantList &entries)
{
    static const QRegularExpression hash(u"^[0-9a-f]{64}$"_s);
    if (m_store->busy() || !available())
        return;
    QJsonArray list = m_store->extra(u"appimages"_s);
    QStringList added;
    for (const QVariant &value : entries) {
        const QVariantMap entry = value.toMap();
        const QString id = entry[u"id"_s].toString();
        if (!validId(id) || !item(id).isEmpty() || added.contains(id) || !hash.match(entry[u"sha256"_s].toString()).hasMatch()
            || !entry[u"file"_s].toString().startsWith("https://"_L1))
            continue;
        QJsonObject clean;
        for (const QString &part : { u"id"_s, u"name"_s, u"version"_s, u"link"_s, u"file"_s, u"sha256"_s })
            if (const QString text = entry[part].toString(); !text.isEmpty())
                clean.insert(part, text);
        list.append(clean);
        added << id;
    }
    if (added.isEmpty() || !m_store->setExtra(u"appimages"_s, list))
        return;
    reload();
    m_queue += added;
    restoreNext();
}

void AppImages::restoreNext()
{
    while (!busy() && !m_queue.isEmpty())
        restore(m_queue.takeFirst());
}

void AppImages::remove(const QString &id)
{
    if (busy() || !validId(id))
        return;
    QFile::remove(menuFile(id));
    QProcess::startDetached(u"update-desktop-database"_s, { u"-q"_s, menuFolder() });
    removeFolder(appsFolder() + u'/' + id);
    m_items.removeIf([&id](const QVariant &item) { return item.toMap()[u"id"_s] == id; });
    record();
    emit changed();
}

bool AppImages::open(const QString &id) const
{
    return validId(id) && Trial::launch(Trial::line(menuFile(id)));
}

// ---- State ---- //

void AppImages::cancel()
{
    m_queue.clear();
    if (busy())
        fail({});
}

void AppImages::acknowledge()
{
    if (!busy())
        setState(u"idle"_s);
}

void AppImages::clean()
{
    if (QNetworkReply *reply = m_reply) {
        m_reply = nullptr;
        reply->abort();
    }
    if (QProcess *process = m_process) {
        m_process = nullptr;
        process->kill();
        process->waitForFinished(2000);
    }
    m_file.close();
    if (m_work) {
        removeFolder(m_work->path());
        m_work.reset();
    }
}

// An empty problem is a cancellation.
void AppImages::fail(const QString &problem)
{
    clean();
    if (m_restoring) {
        m_problems[m_id] = problem;
        reload();
    }
    setState(problem.isEmpty() ? u"idle"_s : u"failed"_s, problem);
}

void AppImages::setProgress(double value)
{
    m_progress = value;
    emit progressChanged();
}

void AppImages::setState(const QString &state, const QString &problem)
{
    m_state = state;
    m_problem = problem;
    emit stateChanged();
    // Later: the caller is not finished yet.
    if (!busy() && !m_queue.isEmpty())
        QMetaObject::invokeMethod(this, &AppImages::restoreNext, Qt::QueuedConnection);
}
