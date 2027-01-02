#include "pictures.h"
#include "flakes.h"
#include "forge.h"
#include "desktop.h"
#include "store.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QImageReader>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {

constexpr int side = 256;
constexpr qint64 heaviest = 3'000'000;
constexpr int patience = 3; // days before a flake without a picture is searched again

// A README can point anywhere: only the public web is asked.
bool allowed(const QUrl &url)
{
    return url.isValid() && url.scheme() == "https"_L1 && url.host().contains(u'.') && QHostAddress(url.host()).isNull();
}

// A square one that shows something. The banners, the badges and the screenshots are too wide.
QImage read(QByteArray data)
{
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const QSize size = reader.size();
    if (!size.isValid() || size.width() > 4096 || size.height() > 4096)
        return {};
    const bool drawing = reader.format().startsWith("svg");
    if ((!drawing && std::min(size.width(), size.height()) < 32) || std::max(size.width(), size.height()) > 1.35 * std::min(size.width(), size.height()))
        return {};
    if (drawing)
        reader.setScaledSize(size.scaled(side, side, Qt::KeepAspectRatio));
    QImage image = reader.read().convertToFormat(QImage::Format_ARGB32);
    if (image.isNull())
        return {};
    if (std::max(image.width(), image.height()) > side)
        image = image.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    qint64 seen = 0;
    qint64 black = 0;
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x)
            if (qAlpha(line[x]) > 127) {
                ++seen;
                black += qGray(line[x]) < 45;
            }
    }
    const qint64 all = qint64(image.width()) * image.height();
    if (seen * 50 < all)
        return {};
    // A drawing that is mostly black, without a background, disappears on a dark card.
    if (seen * 10 < all * 9 && black * 2 > seen) {
        QImage tile(side, side, QImage::Format_ARGB32);
        tile.fill(Qt::transparent);
        QPainter painter(&tile);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QPainterPath shape;
        shape.addRoundedRect(0, 0, side, side, side * 0.24, side * 0.24);
        painter.fillPath(shape, Qt::white);
        const QSize inner = image.size().scaled(side * 0.68, side * 0.68, Qt::KeepAspectRatio);
        painter.drawImage(QRect(QPoint((side - inner.width()) / 2, (side - inner.height()) / 2), inner), image);
        painter.end();
        return tile;
    }
    return image;
}

QString attribute(const QString &tag, const QString &name)
{
    const QRegularExpression wanted(u"\\b"_s + name + u"\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)'|([^\\s>]+))"_s, QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = wanted.match(tag);
    return (match.captured(1) + match.captured(2) + match.captured(3)).replace("&amp;"_L1, "&"_L1).trimmed();
}

// "Claude Code" and "claude-code" are "claude-code". What only speaks of Nix is left out: "nix-flatpak", "TwintailFlake".
QStringList spellings(const QString &name)
{
    static const QRegularExpression separators(u"[^a-z0-9]+"_s);
    static const QRegularExpression nix(u"^nix-|[-]?(nix|flake)$"_s);
    QString plain = name.toLower().replace(separators, u"-"_s);
    while (plain.endsWith(u'-'))
        plain.chop(1);
    QStringList list { plain, QString(plain).remove(nix) };
    list.removeAll(QString());
    list.removeDuplicates();
    return list;
}

} // namespace

Pictures::Pictures(const Store *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_folder(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/pictures/"_s)
{
    // Some of the old ones are black on a dark card.
    removeFolder(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/flakes"_s);
    m_network.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    // The results of the searches are kept too: only the last ones stay.
    const QFileInfoList files = QDir(m_folder).entryInfoList(QDir::Files, QDir::Time);
    for (const QFileInfo &file : files.mid(1500))
        QFile::remove(file.filePath());
    // The cards of a page ask one by one, Nix answers for all of them.
    m_settle.setSingleShot(true);
    m_settle.setInterval(300);
    connect(&m_settle, &QTimer::timeout, this, &Pictures::ask);
}

// What an earlier search found. A null text means that it was never searched.
QString Pictures::kept(const QString &id, const QString &file)
{
    if (const auto known = m_known.constFind(id); known != m_known.cend())
        return *known;
    if (QFileInfo::exists(file + u".png"_s))
        return m_known[id] = QUrl::fromLocalFile(file + u".png"_s).toString();
    if (const QFileInfo nothing(file + u".none"_s); nothing.exists() && nothing.lastModified().daysTo(QDateTime::currentDateTime()) < patience)
        return m_known[id] = u""_s;
    return {};
}

QString Pictures::find(const QString &project, const QString &label, const QString &version, const QString &name, const QString &homepage)
{
    // Not the version: an update keeps the picture.
    const QString id = Forge::source(project).toLower() + u'#' + label;
    const QString file = m_folder + QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha1).toHex());
    if (const QString found = kept(id, file); !found.isNull())
        return found;
    m_known[id] = u""_s;

    // The name of the menu first: a label can be "nvidia", and that is not the application.
    const QStringList names = [&] {
        QStringList list = spellings(name) + spellings(label == "default"_L1 ? project.section(u'/', -1) : label);
        list.removeDuplicates();
        return list;
    }();
    auto task = std::make_shared<Search>();
    task->id = id;
    task->file = file;
    const auto icons = [this, task = std::weak_ptr(task), names] { collections(task.lock(), names); };
    const auto logo = [this, task = std::weak_ptr(task), project, version] { readme(task.lock(), project, version.isEmpty() ? u"HEAD"_s : version); };
    // One package among others has its own picture, the README only has the one of the project.
    if (label == "default"_L1)
        task->steps << logo << icons;
    else
        task->steps << icons << logo;
    this->homepage(task, homepage, project);
    task->steps << [this, task = std::weak_ptr(task), project] { author(task.lock(), project); };

    // Queued: a binding asks, it must not change what it reads.
    QMetaObject::invokeMethod(this, [this, task] { next(task); }, Qt::QueuedConnection);
    return {};
}

// ---- Applications of nixpkgs ---- //

QString Pictures::application(const QString &key, const QString &packageName, bool search)
{
    if (!key.startsWith("nix:"_L1))
        return {};
    const QString file = m_folder + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex());
    if (const QString found = kept(key, file); !found.isNull())
        return found;
    // Until the system is read, nobody knows if it is installed.
    if (!search || m_store->systemPackages().isEmpty())
        return {};
    m_known[key] = u""_s;
    if (QFile icon(installed(packageName)); icon.exists() && icon.open(QIODevice::ReadOnly) && save(key, file, icon.readAll()))
        return m_known[key];

    // "proton-ge-bin", "audacity_4": the end only says how it is packaged.
    static const QRegularExpression ending(u"([-_](bin|unwrapped|wrapped|desktop|gui|gtk[34]?|qt[56]?|wayland|git|nightly|beta|fhs|[0-9]+))+$"_s, QRegularExpression::CaseInsensitiveOption);
    QStringList names;
    for (const QString &name : { key.section(u':', 1).section(u'.', -1), packageName })
        names << spellings(name) << spellings(QString(name).remove(ending));
    names.removeDuplicates();
    auto task = std::make_shared<Search>();
    task->id = key;
    task->file = file;
    task->steps << [this, task = std::weak_ptr(task), names] { collections(task.lock(), names); } << [this, task = std::weak_ptr(task), key] {
        m_waiting[key] = task.lock();
        m_settle.start();
    };
    QMetaObject::invokeMethod(this, [this, task] { next(task); }, Qt::QueuedConnection);
    return {};
}

QString Pictures::product(const QString &key, const QStringList &names, const QString &homepage)
{
    // With the site: another one can have a better picture.
    const QString id = u"product:"_s + key + u'#' + homepage;
    const QString file = m_folder + QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha1).toHex());
    if (const QString found = kept(id, file); !found.isNull())
        return found;
    m_known[id] = u""_s;
    QStringList plain;
    for (const QString &name : names)
        plain << spellings(name);
    plain.removeDuplicates();
    auto task = std::make_shared<Search>();
    task->id = id;
    task->file = file;
    // The list can give the picture itself.
    static const QRegularExpression drawing(u"\\.(png|svg)$"_s);
    if (homepage.contains(drawing))
        task->links << QUrl(homepage);
    task->steps << [this, task = std::weak_ptr(task), plain] { collections(task.lock(), plain); } << [this, task = std::weak_ptr(task), names] {
        // The names of Flathub are written with their capitals there.
        static const QRegularExpression safe(u"^[A-Za-z0-9][A-Za-z0-9._-]*$"_s);
        for (const QString &name : names)
            if (name.contains(safe))
                task.lock()->links << QUrl(u"https://raw.githubusercontent.com/PapirusDevelopmentTeam/papirus-icon-theme/master/Papirus/64x64/apps/"_s + name + u".svg"_s);
        next(task.lock());
    };
    if (task->links.isEmpty())
        this->homepage(task, homepage, {}, key.section(u'-', 1));
    QMetaObject::invokeMethod(this, [this, task] { next(task); }, Qt::QueuedConnection);
    return {};
}

// The icon of its menu entry, in its own folder of the Nix store.
QString Pictures::installed(const QString &packageName) const
{
    if (packageName.isEmpty())
        return {};
    for (const QString &package : m_store->packages({ packageName })) {
        const QDir entries(package + u"/share/applications"_s);
        for (const QString &entry : entries.entryList({ u"*.desktop"_s }, QDir::Files)) {
            const QString icon = readDesktop(entries.filePath(entry)).value(u"Icon"_s);
            if (icon.isEmpty())
                continue;
            if (icon.startsWith(u'/')) {
                if (QFileInfo::exists(icon))
                    return icon;
                continue;
            }
            // The drawing, else the biggest picture.
            QString best;
            qint64 size = 0;
            for (const QString &folder : { package + u"/share/icons"_s, package + u"/share/pixmaps"_s }) {
                QDirIterator files(folder, { icon + u".svg"_s, icon + u".png"_s }, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
                while (files.hasNext()) {
                    const QFileInfo file(files.next());
                    const qint64 weight = file.suffix() == "svg"_L1 ? heaviest : file.size();
                    if (file.size() < heaviest && weight > size) {
                        best = file.filePath();
                        size = weight;
                    }
                }
            }
            if (!best.isEmpty())
                return best;
        }
    }
    return {};
}

void Pictures::ask()
{
    if (!m_asked.isEmpty() || m_waiting.isEmpty())
        return;
    m_asked = m_waiting.keys();
    emit homepagesWanted(m_asked);
}

void Pictures::answer(const QStringList &keys, const QVariantMap &details)
{
    for (const QString &key : keys) {
        if (!m_asked.contains(key))
            continue;
        m_asked.removeAll(key);
        const Task task = m_waiting.take(key);
        if (!task)
            continue;
        task->offline = task->offline || details.isEmpty();
        homepage(task, details[key].toMap()[u"homepage"_s].toString(), {});
        next(task);
    }
    if (m_asked.isEmpty() && !m_waiting.isEmpty())
        m_settle.start();
}

// ---- Search ---- //

void Pictures::collections(const Task &task, const QStringList &names)
{
    for (const QString &one : names)
        task->links << QUrl(u"https://raw.githubusercontent.com/lobehub/lobe-icons/master/packages/static-svg/icons/"_s + QString(one).remove(u'-') + u"-color.svg"_s)
                    << QUrl(u"https://raw.githubusercontent.com/homarr-labs/dashboard-icons/main/png/"_s + one + u".png"_s);
    next(task);
}

void Pictures::author(const Task &task, const QString &project)
{
    const QString person = Forge::path(project).section(u'/', 0, 0);
    // The second address does not know the recent accounts.
    if (Forge::name(project) == "github"_L1)
        task->links << QUrl(u"https://github.com/"_s + person + u".png?size=256"_s) << QUrl(u"https://avatars.githubusercontent.com/"_s + person + u"?s=256"_s);
    next(task);
}

// A site that is a project: another README and another author, when "project" only packages it.
// With "owner", the picture of the author only counts for an account that has this name: the others show a person.
void Pictures::homepage(const Task &task, const QString &homepage, const QString &project, const QString &owner)
{
    const QUrl address(homepage);
    const QString other = Forge::project(Flakes::address(homepage).section(u'?', 0, 0).section(u'/', 0, 1));
    if (!other.isEmpty()) {
        if (other.compare(project, Qt::CaseInsensitive) != 0)
            task->steps << [this, task = std::weak_ptr(task), other] { readme(task.lock(), other, u"HEAD"_s); };
        if (other.compare(project, Qt::CaseInsensitive) != 0 && Forge::path(other).section(u'/', 0, 0).contains(owner, Qt::CaseInsensitive))
            task->steps << [this, task = std::weak_ptr(task), other] { author(task.lock(), other); };
    } else if (allowed(address)) {
        task->steps << [this, task = std::weak_ptr(task), address] { site(task.lock(), address); };
    }
}

bool Pictures::save(const QString &id, const QString &name, const QByteArray &data)
{
    const QImage image = data.isEmpty() ? QImage() : read(data);
    QSaveFile file(name + u".png"_s);
    if (image.isNull() || !QDir().mkpath(m_folder) || !file.open(QIODevice::WriteOnly) || !image.save(&file, "PNG") || !file.commit())
        return false;
    QFile::remove(name + u".none"_s);
    m_known[id] = QUrl::fromLocalFile(name + u".png"_s).toString();
    return true;
}

// The next picture, else the next place.
void Pictures::next(const Task &task)
{
    if (!task->links.isEmpty()) {
        get(task, task->links.takeFirst(), [this, task](const QByteArray &data, const QUrl &) {
            if (!save(task->id, task->file, data)) {
                next(task);
                return;
            }
            ++m_revision;
            emit changed();
        });
        return;
    }
    if (!task->steps.isEmpty()) {
        task->steps.takeFirst()();
        return;
    }
    if (task->offline)
        return;
    QDir().mkpath(m_folder);
    QFile nothing(task->file + u".none"_s);
    nothing.remove(); // its date is the one of the search
    if (!nothing.open(QIODevice::WriteOnly))
        qWarning() << "cannot write" << nothing.fileName();
}

// Gives nothing when it fails.
void Pictures::get(const Task &task, const QUrl &url, const std::function<void(const QByteArray &, const QUrl &)> &done)
{
    if (!allowed(url)) {
        QMetaObject::invokeMethod(this, [done, url] { done({}, url); }, Qt::QueuedConnection);
        return;
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, u"nihility-center"_s);
    request.setTransferTimeout(10000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received) {
        if (received > heaviest)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [task, reply, done] {
        reply->deleteLater();
        if (!reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid())
            task->offline = true;
        done(reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray(), reply->url());
    });
}

// ---- Places ---- //

void Pictures::readme(const Task &task, const QString &project, const QString &version)
{
    get(task, QUrl(Forge::raw(project, version, u"README.md"_s)), [this, task, project, version](const QByteArray &data, const QUrl &) {
        static const QRegularExpression picture(u"<img\\b[^>]*>|!\\[([^\\]]*)\\]\\(\\s*<?([^)\\s>]+)"_s, QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression never(u"shields\\.io|badge|/workflows/|banner|screenshot|preview|star-history|contrib|\\.gif"_s, QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression logo(u"logo|icon"_s, QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression page(u"^https://github\\.com/([^/]+/[^/]+)/(?:blob|raw)/(.+?)(?:\\?.*)?$"_s);
        QList<QUrl> named;
        QList<QUrl> others;
        const QString text = QString::fromUtf8(data);
        for (const QRegularExpressionMatch &match : picture.globalMatch(text)) {
            const bool html = match.captured(2).isEmpty();
            QString link = html ? attribute(match.captured(), u"src"_s) : match.captured(2);
            const QString alt = html ? attribute(match.captured(), u"alt"_s) : match.captured(1);
            if (link.isEmpty() || link.contains(never))
                continue;
            if (const QRegularExpressionMatch file = page.match(link); file.hasMatch())
                link = u"https://raw.githubusercontent.com/"_s + file.captured(1) + u'/' + file.captured(2);
            else if (!link.contains("://"_L1) && !link.startsWith("//"_L1)) {
                if (link.contains(".."_L1) || link.startsWith("data:"_L1))
                    continue;
                link = Forge::raw(project, version, QString(link).remove(QRegularExpression(u"^(\\./|/)+"_s)).section(u'?', 0, 0));
            }
            // The logo is at the top. Further, a picture without that name shows something else.
            if (link.contains(logo) || alt.contains(logo))
                named << QUrl(link);
            else if (match.capturedStart() < 1500)
                others << QUrl(link);
        }
        task->links = named.mid(0, 3) + others.mid(0, 2);
        next(task);
    });
}

void Pictures::site(const Task &task, const QUrl &homepage)
{
    get(task, homepage, [this, task](const QByteArray &data, const QUrl &address) {
        static const QRegularExpression link(u"<link\\b[^>]*>"_s, QRegularExpression::CaseInsensitiveOption);
        QList<QUrl> big;
        QList<QUrl> small;
        const QString text = QString::fromUtf8(data);
        for (const QRegularExpressionMatch &match : link.globalMatch(text)) {
            const QString kind = attribute(match.captured(), u"rel"_s).toLower();
            const QString file = attribute(match.captured(), u"href"_s);
            if (!kind.contains("icon"_L1) || kind.contains("mask"_L1) || file.isEmpty())
                continue;
            // Made for the screen of a phone, or for any size.
            (kind.contains("apple"_L1) || file.contains(".svg"_L1) ? big : small) << address.resolved(QUrl(file));
        }
        task->links = big.mid(0, 2) + small.mid(0, 3);
        if (!data.isEmpty())
            task->links << address.resolved(QUrl(u"/favicon.ico"_s));
        next(task);
    });
}
