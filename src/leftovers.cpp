#include "leftovers.h"
#include "appimages.h"
#include "desktop.h"
#include "store.h"

#include <QDir>
#include <QFileInfo>
#include <QDateTime>
#include <QDirIterator>
#include <QFutureWatcher>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QtConcurrentRun>

#include <algorithm>
#include <utility>

#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

QString place(QStandardPaths::StandardLocation location)
{
    return QDir::cleanPath(QStandardPaths::writableLocation(location));
}

QString configFolder() { return place(QStandardPaths::GenericConfigLocation); }
QString dataFolder() { return place(QStandardPaths::GenericDataLocation); }
QString cacheFolder() { return place(QStandardPaths::GenericCacheLocation); }
QString stateFolder() { return place(QStandardPaths::GenericStateLocation); }

// Used by the whole session, or full of keys: an application with one of these names never takes them away.
bool shared(const QString &name)
{
    static const QSet<QString> names { u"applications"_s, u"autostart"_s, u"backgrounds"_s, u"bin"_s, u"cache"_s, u"config"_s, u"containers"_s,
        u"dbus1"_s, u"dconf"_s, u"desktop"_s, u"desktopdirectories"_s, u"direnv"_s, u"environmentd"_s, u"flatpak"_s, u"fontconfig"_s, u"fonts"_s,
        u"gnupg"_s, u"gtk20"_s, u"gtk30"_s, u"gtk40"_s, u"gvfsmetadata"_s, u"homemanager"_s, u"icons"_s, u"keyrings"_s, u"kwalletd"_s, u"local"_s,
        u"menus"_s, u"mesashadercache"_s, u"mime"_s, u"nihilitycenter"_s, u"nihilityos"_s, u"nix"_s, u"nixdefexpr"_s, u"nixos"_s, u"nixpkgs"_s, u"nixprofile"_s,
        u"passwordstore"_s, u"pki"_s, u"pulse"_s, u"qt5ct"_s, u"qt6ct"_s, u"sounds"_s, u"ssh"_s, u"state"_s, u"systemd"_s,
        u"themes"_s, u"thumbnails"_s, u"trash"_s, u"userdirs"_s, u"var"_s, u"wallpapers"_s, u"wireplumber"_s, u"xdgdesktopportal"_s };
    return names.contains(name);
}

// The first word of a command that says nothing about the application.
bool wrapper(const QString &name)
{
    static const QSet<QString> names { u"env"_s, u"sh"_s, u"bash"_s, u"python"_s, u"python3"_s, u"java"_s, u"electron"_s, u"flatpak"_s, u"apprun"_s,
        u"appimagerun"_s, u"steamrun"_s, u"nix"_s, u"sudo"_s, u"pkexec"_s, u"default"_s, u"app"_s };
    return names.contains(name) || name.startsWith("electron"_L1);
}

// Accounts, keys and money: never a residue, and never certain when their application leaves.
bool precious(const QString &name)
{
    static const QSet<QString> names { u"aws"_s, u"azure"_s, u"age"_s, u"sops"_s, u"kube"_s, u"docker"_s, u"gcloud"_s, u"gh"_s, u"git"_s, u"minisign"_s,
        u"electrum"_s, u"bitcoin"_s, u"ethereum"_s, u"bitmonero"_s, u"monero"_s, u"exodus"_s, u"ledgerlive"_s, u"keepass"_s, u"keepassxc"_s, u"mail"_s,
        u"thunderbird"_s, u"evolution"_s, u"goa10"_s, u"session"_s, u"qtproject"_s, u"gstreamer10"_s, u"vulkan"_s, u"tpm2tss"_s, u"yubico"_s, u"rclone"_s };
    return names.contains(name) || shared(name);
}

// The names that a menu entry gives to its application.
QStringList entryNames(const QString &file, bool title = true)
{
    const QString base = QFileInfo(file).completeBaseName();
    const QMap<QString, QString> desktop = readDesktop(file);
    QStringList words { base.section(u'.', -1), desktop.value(u"StartupWMClass"_s) };
    if (title)
        words << desktop.value(u"Name"_s);
    if (const QStringList line = QProcess::splitCommand(desktop.value(u"Exec"_s)); !line.isEmpty())
        words << line.first().section(u'/', -1);
    return words;
}

// "gimp" for "nix:gimp", the project for a flake that has no better name.
QString called(const QString &key)
{
    const QString last = key.section(u'#', 1);
    return last.isEmpty() ? key.section(u':', 1).section(u'.', -1) : last == "default"_L1 || last.contains(u'.') ? key.section(u'/', 1, 1) : last;
}

double sizeOf(const QString &path)
{
    QProcess du;
    du.start(u"du"_s, { u"-sx"_s, u"--block-size=1"_s, u"--"_s, path });
    du.waitForFinished(-1);
    return du.readAllStandardOutput().split('\t').first().toDouble();
}

} // namespace

Leftovers::Leftovers(Store *store, AppImages *images, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_images(images)
{
    connect(store, &Store::changed, this, [this] {
        if (!m_store->busy())
            m_plans.removeIf([this](const auto &plan) { return m_store->status(plan.key(), {}) != "removing"_L1; });
    });
    // Another application of the family can have installed one of them again.
    connect(store, &Store::elsewhere, this, [this] {
        if (m_scan.isEmpty())
            return;
        m_scan.clear();
        m_residues.clear();
        emit changed();
    });
    // Another list of applications: what was found is not certain anymore.
    connect(store, &Store::stateChanged, this, [this] {
        if (m_store->task().isEmpty() && (m_store->state() == "done"_L1 || m_store->state() == "reboot"_L1) && !m_scan.isEmpty()) {
            m_scan.clear();
            m_residues.clear();
            emit changed();
        }
    });
    connect(images, &AppImages::changed, this, [this, count = images->items().size()]() mutable {
        if (std::exchange(count, m_images->items().size()) == m_images->items().size() || m_scan.isEmpty())
            return;
        m_scan.clear();
        m_residues.clear();
        emit changed();
    });
    connect(store, &Store::removed, this, [this](const QStringList &keys) {
        QStringList paths;
        for (const QString &key : keys)
            paths += m_plans.take(key);
        remove(paths);
    });
}

QString Leftovers::simple(const QString &name)
{
    static const QRegularExpression other(u"[^\\p{L}\\p{N}]+"_s);
    return name.toLower().remove(other);
}

// ---- Names ---- //

Leftovers::Names Leftovers::names(const QString &key, const QString &packageName) const
{
    Names names;
    const QString id = key.section(u':', 1);
    names.kept = { m_store->flake() };
    if (key.startsWith("flathub:"_L1)) {
        names.flatpak = id;
        return names;
    }

    if (key == "service:flatpak"_L1) {
        names.flatpak = u"*"_s;
        return names;
    }

    QStringList words;
    QStringList titles; // "Notes" or "Music" can also be a folder of the user: never certain
    QStringList entries; // .desktop files
    QSet<QString> own;
    QStringList leaving; // its packages
    if (key.startsWith("appimage:"_L1)) {
        const QDir app(AppImages::folder() + u'/' + id + u"/app"_s);
        for (const QString &file : app.entryList({ u"*.desktop"_s }, QDir::Files | QDir::Hidden))
            entries << app.filePath(file);
        words << id;
    } else {
        const QString attribute = id.section(u'#', 1);
        words << (!key.startsWith("flake:"_L1) ? id.section(u'.', -1) : attribute == "default"_L1 || attribute.contains(u'.') ? id.section(u'/', 1, 1) : attribute);
        if (!packageName.isEmpty())
            words << packageName;
        leaving = m_store->packages(words);
        for (const QString &package : std::as_const(leaving)) {
            own.insert(simple(Store::packageName(package)));
            const QDir folder(package + u"/share/applications"_s);
            for (const QString &file : folder.entryList({ u"*.desktop"_s }, QDir::Files))
                entries << folder.filePath(file);
        }
    }
    for (const QString &file : std::as_const(entries)) {
        names.files.insert(QFileInfo(file).completeBaseName().toLower());
        words << entryNames(file, false);
        titles << readDesktop(file).value(u"Name"_s);
    }

    // "zen-browser" can keep its things in "zen": close, but not certain.
    static const QRegularExpression ending(u"([-_ ](browser|desktop|bin|beta|app|launcher|client|unwrapped|wayland|git|nightly|stable|fhs|nix|appimage))+$"_s,
        QRegularExpression::CaseInsensitiveOption);
    for (const QString &word : std::as_const(words)) {
        const QString exact = simple(word);
        const QString close = simple(QString(word).remove(ending));
        if (exact.size() > 1 && !wrapper(exact))
            names.exact.insert(exact);
        if (close.size() > 1 && !wrapper(close))
            names.close.insert(close);
    }
    for (const QString &title : std::as_const(titles))
        if (const QString name = simple(title); name.size() > 1 && !wrapper(name))
            names.close.insert(name);

    // Two applications with the same name share their folders.
    for (const QString &other : m_store->managed() + m_store->flakes()) {
        if (other == key || m_store->status(other, {}) == "removing"_L1 || other.startsWith("flathub:"_L1))
            continue;
        names.claimed.insert(simple(called(other)));
    }
    names.others = names.claimed;
    for (const QString &other : m_store->systemPackages())
        if (const QString name = simple(other); !own.contains(name))
            names.others.insert(name);
    names.leaving = leaving;
    names.staying = m_store->packages();
    names.staying.removeIf([&](const QString &path) { return leaving.contains(path) || path.endsWith("-home-manager-path"_L1); }); // that one holds all the others
    // The same program twice, from nixpkgs and from a flake: one of them stays.
    QSet<QString> programs;
    for (const QString &path : std::as_const(leaving))
        for (const QString &program : QDir(path + u"/bin"_s).entryList(QDir::Files | QDir::System)) {
            if (programs.contains(program))
                names.others.insert(simple(program));
            programs.insert(program);
        }
    for (const QVariant &value : m_images->items())
        if (const QVariantMap item = value.toMap(); key != u"appimage:"_s + item[u"id"_s].toString() && !item[u"missing"_s].toBool())
            names.others.insert(simple(item[u"name"_s].toString()));
    return names;
}

// ---- Search ---- //

// Real files of this user in the home folder. A link belongs to the configuration, and what it leads to is not touched.
bool Leftovers::allowed(const QString &path, const QStringList &kept)
{
    const QString home = QDir::homePath();
    if (path != QDir::cleanPath(path) || !path.startsWith(home + u'/'))
        return false;
    for (const QString &base : { home, configFolder(), dataFolder(), cacheFolder(), stateFolder(), home + u"/.var/app"_s, dataFolder() + u"/flatpak/overrides"_s })
        if (base == path || base.startsWith(path + u'/'))
            return false;
    const QString real = QFileInfo(path).canonicalFilePath();
    for (const QString &folder : kept) {
        const QString other = QFileInfo(folder).canonicalFilePath();
        if (!other.isEmpty() && (other == real || other.startsWith(real + u'/') || real.startsWith(other + u'/')))
            return false;
    }
    struct stat info {};
    if (::lstat(QFile::encodeName(path).constData(), &info) != 0 || info.st_uid != ::getuid() || !(S_ISDIR(info.st_mode) || S_ISREG(info.st_mode)))
        return false;
    // Another disk that is mounted inside would be emptied.
    for (const QStorageInfo &disk : QStorageInfo::mountedVolumes())
        if (disk.rootPath() == real || disk.rootPath().startsWith(real + u'/'))
            return false;
    // Written by the configuration: it would come back at the next rebuild.
    if (S_ISDIR(info.st_mode))
        for (const QFileInfo &entry : QDir(path).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
            if (entry.isSymLink() && (entry.symLinkTarget().startsWith("/nix/store/"_L1)
                    || std::any_of(kept.begin(), kept.end(), [&](const QString &folder) { return !folder.isEmpty() && entry.symLinkTarget().startsWith(folder + u'/'); })))
                return false;
    return true;
}

QList<Leftovers::Found> Leftovers::find(const Names &names)
{
    const QString home = QDir::homePath();
    QMap<QString, bool> found; // path, sure
    const auto add = [&](const QString &path, bool sure) {
        if (!found.contains(path) && allowed(path, names.kept))
            found.insert(path, sure);
    };

    if (!names.flatpak.isEmpty()) {
        for (const QString &folder : { home + u"/.var/app"_s, dataFolder() + u"/flatpak/overrides"_s })
            for (const QString &id : names.flatpak == "*"_L1 ? QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot) : QStringList { names.flatpak })
                add(folder + u'/' + id, true);
        add(configFolder() + u"/autostart/"_s + names.flatpak + u".desktop"_s, true);
    } else {
        QSet<QString> files = names.files;
        files.removeIf([&](const QString &file) { return names.others.contains(simple(file.section(u'.', -1))); });
        // 0: another name, 1: close, 2: the same.
        const auto match = [&](const QFileInfo &entry) {
            QString file = entry.fileName();
            if (file.startsWith(u'.'))
                file.remove(0, 1);
            static const QRegularExpression ending(u"(\\.(conf|ini|json|jsonc|toml|ya?ml|cfg|log|db|sqlite)|rc)$"_s);
            QString name = simple(file);
            // "dolphinrc", "app.conf"
            if (entry.isFile() && !names.exact.contains(name) && !files.contains(file.toLower()))
                name = simple(file.remove(ending));
            if (name.isEmpty() || shared(name) || names.others.contains(name))
                return 0;
            if (precious(name))
                return names.exact.contains(name) || names.close.contains(name) || files.contains(file.toLower()) ? 1 : 0;
            return names.exact.contains(name) || files.contains(file.toLower()) ? 2 : names.close.contains(name) ? 1 : 0;
        };
        const QStringList bases { configFolder(), dataFolder(), cacheFolder(), stateFolder(), home };
        const auto all = QDir::Dirs | QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks;
        for (const QString &base : bases) {
            for (const QFileInfo &entry : QDir(base).entryInfoList(all)) {
                // In the home folder itself, the folders without a dot are the ones of the user.
                if (base == home && !entry.fileName().startsWith(u'.'))
                    continue;
                if (const int level = match(entry)) {
                    add(entry.filePath(), level == 2);
                    continue;
                }
                // "BraveSoftware/Brave-Browser", ".mozilla/firefox": the folder of a company. Another application can use the same word there.
                if (!entry.isDir() || bases.contains(entry.filePath()) || shared(simple(entry.fileName())))
                    continue;
                for (const QFileInfo &inside : QDir(entry.filePath()).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks))
                    if (!bases.contains(inside.filePath()) && match(inside) == 2)
                        add(inside.filePath(), false);
            }
        }
        for (const QString &file : std::as_const(files))
            for (const QFileInfo &entry : QDir(configFolder() + u"/autostart"_s).entryInfoList({ file + u".desktop"_s }, QDir::Files | QDir::NoSymLinks))
                add(entry.filePath(), true);
    }

    QList<Found> list;
    for (auto it = found.cbegin(); it != found.cend(); ++it)
        list.append({ it.key(), sizeOf(it.key()), it.value() });
    std::stable_sort(list.begin(), list.end(), [](const Found &a, const Found &b) { return a.sure > b.sure; });
    return list;
}

void Leftovers::searchAll(const QVariantList &applications)
{
    const int turn = ++m_turn;
    m_items.clear();
    QList<std::pair<QString, Names>> wanted;
    for (const QVariant &value : applications) {
        const QVariantMap application = value.toMap();
        const QString key = application[u"key"_s].toString();
        if (key.startsWith("appimage:"_L1) || Store::validKey(key))
            wanted.append({ key, names(key, application[u"packageName"_s].toString()) });
    }
    m_searching = !wanted.isEmpty();
    emit changed();
    if (!m_searching)
        return;
    using Results = QList<std::pair<QString, Found>>;
    auto *watcher = new QFutureWatcher<Results>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, turn] {
        watcher->deleteLater();
        if (turn != m_turn)
            return;
        const QString home = QDir::homePath();
        for (const auto &[key, found] : watcher->result())
            m_items << QVariantMap { { u"key"_s, key }, { u"path"_s, found.path }, { u"shown"_s, u'~' + found.path.mid(home.size()) }, { u"size"_s, found.size }, { u"sure"_s, found.sure } };
        m_searching = false;
        emit changed();
    });
    watcher->setFuture(QtConcurrent::run([wanted]() mutable {
        Results results;
        QHash<QString, QStringList> programs; // by package
        QStringList leaving;
        for (auto &[key, names] : wanted) {
            for (const QString &path : std::as_const(names.staying))
                if (!programs.contains(path)) {
                    QStringList words = QDir(path + u"/bin"_s).entryList(QDir::Files | QDir::System);
                    const QDir menu(path + u"/share/applications"_s);
                    for (const QString &file : menu.entryList({ u"*.desktop"_s }, QDir::Files))
                        words << entryNames(menu.filePath(file), false);
                    for (QString &word : words)
                        word = simple(word);
                    words.removeIf([](const QString &word) { return word.isEmpty() || wrapper(word); });
                    programs[path] = words;
                }
            // The package of a flake can have another name than the flake: it is the only one with this program.
            if (key.startsWith("flake:"_L1) && names.leaving.isEmpty()) {
                QStringList same = names.staying;
                same.removeIf([&](const QString &path) {
                    return names.claimed.contains(simple(Store::packageName(path))) || std::ranges::none_of(programs[path], [&](const QString &word) { return names.exact.contains(word); });
                });
                if (same.size() == 1)
                    names.leaving = same;
            }
            leaving += names.leaving;
        }
        for (auto &[key, names] : wanted) {
            // "emacs-pgtk" also uses the folder of "emacs": what the packages that stay start counts, not only their names.
            for (const QString &path : std::as_const(names.staying))
                if (!leaving.contains(path))
                    for (const QString &word : std::as_const(programs[path]))
                        names.others.insert(word);
            for (const Found &found : find(names))
                results.append({ key, found });
        }
        // A folder is listed once, for the application that has its name.
        std::stable_sort(results.begin(), results.end(), [](const auto &a, const auto &b) { return a.second.sure > b.second.sure; });
        QSet<QString> seen;
        results.removeIf([&](const auto &result) { return seen.contains(result.second.path) || (seen.insert(result.second.path), false); });
        return results;
    }));
}

// ---- Residues ---- //

bool Leftovers::scan(const Places &places, QList<Residue> &found)
{
    const QString home = QDir::homePath();
    bool readable = true;
    const auto ask = [&readable](const QStringList &arguments) {
        QProcess nix;
        nix.setStandardErrorFile(QProcess::nullDevice());
        nix.start(u"nix-store"_s, arguments);
        readable = nix.waitForFinished(-1) && nix.exitStatus() == QProcess::NormalExit && nix.exitCode() == 0 && readable;
        return QString::fromUtf8(nix.readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts);
    };
    // The folders with the applications of a system: its own ones, and the ones of the user.
    const auto profiles = [&](const QStringList &systems) {
        QStringList folders;
        for (const QString &system : systems)
            for (const QString &part : { u"/sw"_s, u"/etc/profiles/per-user/"_s + places.user })
                if (const QString real = QFileInfo(system + part).canonicalFilePath(); !real.isEmpty() && !folders.contains(real))
                    folders << real;
        return folders;
    };
    // Their packages, also through Home Manager, then their menu entries.
    const auto applications = [&](const QStringList &folders, bool titles) {
        QStringList words;
        QStringList next = folders;
        for (int depth = 0; depth < 3 && !next.isEmpty(); ++depth) {
            const QStringList paths = ask(QStringList { u"-q"_s, u"--references"_s } + next);
            next = paths.filter(QRegularExpression(u"-home-manager-path$"_s));
            for (const QString &path : paths)
                words << Store::packageName(path);
        }
        for (const QString &folder : folders) {
            const QDir menu(folder + u"/share/applications"_s);
            for (const QString &file : menu.entryList({ u"*.desktop"_s }, QDir::Files))
                words << entryNames(menu.filePath(file), titles);
        }
        return words;
    };

    // ---- What Is Here ---- //
    QStringList now = profiles(places.systems);
    if (now.isEmpty())
        return false;
    for (const QString &path : { home + u"/.nix-profile"_s, stateFolder() + u"/nix/profiles/profile"_s, u"/nix/var/nix/profiles/per-user/"_s + places.user + u"/profile"_s })
        if (const QString real = QFileInfo(path).canonicalFilePath(); !real.isEmpty() && !now.contains(real))
            now << real;
    QSet<QString> here;
    QSet<QString> near; // only the applications: a library with almost the same name says nothing
    for (const QString &word : applications(now, true) + places.here) {
        const QString name = simple(word);
        here.insert(name);
        if (name.size() > 3 && !wrapper(name))
            near.insert(name);
    }
    QStringList everything = now;
    for (const QString &system : places.systems)
        if (const QString real = QFileInfo(system).canonicalFilePath(); !real.isEmpty())
            everything << real;
    for (const QString &path : ask(QStringList { u"-qR"_s } + everything))
        here.insert(simple(Store::packageName(path)));
    for (const QString &folder : std::as_const(now))
        for (const QString &program : QDir(folder + u"/bin"_s).entryList(QDir::Files | QDir::System))
            here.insert(simple(program));
    QSet<QString> flatpaks;
    for (const QString &folder : { u"/var/lib/flatpak/app"_s, dataFolder() + u"/flatpak/app"_s })
        for (const QString &id : QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            flatpaks.insert(id);
            here.insert(simple(id.section(u'.', -1)));
        }
    if (!readable || here.size() < 2)
        return false;

    // ---- What Was Here ---- //
    QHash<QString, QString> gone;
    // Without the titles of the menu: "Files" or "Music" could be anything.
    for (const QString &word : applications(profiles(places.former), false) + places.gone)
        if (const QString name = simple(word); name.size() > 2 && !here.contains(name) && !wrapper(name))
            gone.insert(name, word);
    // The configuration can speak of a folder without a package of this name.
    QSet<QString> written;
    if (!gone.isEmpty() && !places.flake.isEmpty()) {
        static const QRegularExpression other(u"[^\\p{L}\\p{N}_.+-]+"_s);
        QDirIterator files(places.flake, { u"*.nix"_s, u"*.toml"_s, u"*.kdl"_s, u"*.conf"_s, u"*.lua"_s, u"*.fish"_s, u"*.sh"_s, u"*.css"_s, u"*.json"_s },
            QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            QFile file(files.next());
            // Old copies of the configuration speak of everything.
            if (file.fileName().mid(places.flake.size()).startsWith("/backups/"_L1) || file.size() > (1 << 20) || !file.open(QIODevice::ReadOnly))
                continue;
            for (const QString &word : QString::fromUtf8(file.readAll()).split(other, Qt::SkipEmptyParts))
                for (const QString &part : QStringList { word } + word.split(u'.'))
                    if (const QString name = simple(part); gone.contains(name))
                        written.insert(name);
        }
    }

    // ---- The Folders ---- //
    const auto alike = [&near](const QString &name) {
        return std::any_of(near.begin(), near.end(), [&](const QString &one) { return (name.size() > 2 && one.startsWith(name)) || name.startsWith(one); });
    };
    const auto names = [](const QFileInfo &entry) {
        QString file = entry.fileName();
        if (file.startsWith(u'.'))
            file.remove(0, 1);
        static const QRegularExpression ending(u"(\\.(conf|ini|json|jsonc|toml|ya?ml|cfg|log|db|sqlite)|rc)$"_s);
        QStringList names { simple(file) };
        if (entry.isFile())
            names << simple(QString(file).remove(ending));
        // "org.example.App"
        if (file.count(u'.') > 1)
            names << simple(file.section(u'.', -1));
        return names;
    };
    const auto any = [](const QStringList &names, const auto &set) {
        for (const QString &name : names)
            if (set.contains(name))
                return name;
        return QString();
    };
    const auto add = [&](const QFileInfo &entry, const QString &why, const QString &app = {}) {
        if (!allowed(entry.filePath(), { places.flake }))
            return;
        // Home Manager still writes in it.
        QDirIterator links(entry.filePath(), QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (entry.isDir() && links.hasNext())
            if (const QFileInfo link = links.nextFileInfo(); link.isSymLink() && link.symLinkTarget().contains("-home-manager-files/"_L1))
                return;
        Residue residue { entry.filePath(), why, app, sizeOf(entry.filePath()), entry.lastModified().toSecsSinceEpoch() };
        // Small folders with an unknown name are everywhere: they would hide the others.
        if (why == "unknown"_L1 && residue.size < 1e6)
            return;
        if (entry.isDir())
            for (const QFileInfo &inside : QDir(residue.path).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
                residue.date = std::max(residue.date, inside.lastModified().toSecsSinceEpoch());
        found.append(residue);
    };
    const QStringList bases { configFolder(), dataFolder(), cacheFolder(), stateFolder(), home };
    for (const QString &base : bases) {
        for (const QFileInfo &entry : QDir(base).entryInfoList(QDir::Dirs | QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
            const QStringList called = names(entry);
            if ((base == home && !entry.fileName().startsWith(u'.')) || bases.contains(entry.filePath())
                || std::any_of(called.begin(), called.end(), precious) || !any(called, here).isEmpty())
                continue;
            if (const QString name = any(called, gone); !name.isEmpty()) {
                add(entry, written.contains(name) ? u"config"_s : alike(name) ? u"close"_s : u"gone"_s, gone[name]);
                continue;
            }
            if (!entry.isDir())
                continue;
            // The folder of a company can hold several applications.
            const QFileInfoList children = QDir(entry.filePath()).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
            bool used = std::any_of(called.begin(), called.end(), alike);
            bool parts = false;
            for (const QFileInfo &child : children)
                used = !any(names(child), near).isEmpty() || used;
            for (const QFileInfo &child : children)
                if (const QString name = any(names(child), gone); !name.isEmpty() && !child.isSymLink()) {
                    parts = true;
                    add(child, u"inside"_s, gone[name]);
                }
            if (!used && !parts)
                add(entry, u"unknown"_s);
        }
    }
    // Flatpak gives its folders the exact name of the application. It can also install elsewhere, on another disk for example.
    const bool elsewhere = !QDir(u"/etc/flatpak/installations.d"_s).isEmpty();
    for (const QString &folder : { home + u"/.var/app"_s, dataFolder() + u"/flatpak/overrides"_s })
        for (const QFileInfo &entry : QDir(folder).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks))
            if (entry.fileName().count(u'.') > 1 && !flatpaks.contains(entry.fileName()))
                add(entry, elsewhere ? u"unknown"_s : u"flatpak"_s, entry.fileName());

    const auto certain = [](const Residue &one) { return one.why == "gone"_L1 || one.why == "flatpak"_L1; };
    std::stable_sort(found.begin(), found.end(), [&](const Residue &a, const Residue &b) {
        return certain(a) != certain(b) ? certain(a) : a.size > b.size;
    });
    return true;
}

void Leftovers::look()
{
    if (m_scan == "scanning"_L1 || m_erasing > 0 || m_store->busy())
        return;
    acknowledge();
    m_scan = u"scanning"_s;
    m_residues.clear();
    emit changed();

    Places places;
    places.user = qEnvironmentVariable("USER");
    places.flake = m_store->flake();
    const QFileInfo profile(qEnvironmentVariable("NIHILITY_CENTER_PROFILE", u"/nix/var/nix/profiles/system"_s));
    places.systems = { qEnvironmentVariable("NIHILITY_CENTER_SYSTEM", u"/run/current-system"_s), profile.filePath() };
    for (const QString &name : profile.dir().entryList({ profile.fileName() + u"-*-link"_s }, QDir::AllEntries | QDir::System))
        places.former << profile.dir().filePath(name);
    for (const QString &key : m_store->managed() + m_store->flakes())
        places.here << called(key);
    for (const QVariant &value : m_images->items())
        places.here << value.toMap()[u"name"_s].toString() << value.toMap()[u"id"_s].toString();
    for (const QString &key : m_store->formerKeys())
        if (!key.startsWith("service:"_L1) && !key.startsWith("flathub:"_L1))
            places.gone << called(key);

    using Answer = std::pair<bool, QList<Residue>>;
    auto *watcher = new QFutureWatcher<Answer>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        // The list changed meanwhile.
        if (m_scan != "scanning"_L1)
            return;
        const auto [read, found] = watcher->result();
        m_scan = read ? u"done"_s : u"failed"_s;
        const QString home = QDir::homePath();
        for (const Residue &one : found)
            if (read)
                m_residues << QVariantMap { { u"path"_s, one.path }, { u"shown"_s, u'~' + one.path.mid(home.size()) }, { u"size"_s, one.size }, { u"why"_s, one.why },
                    { u"app"_s, one.app }, { u"date"_s, QDateTime::fromSecsSinceEpoch(one.date) } };
        emit changed();
    });
    watcher->setFuture(QtConcurrent::run([places] {
        Answer answer;
        answer.first = scan(places, answer.second);
        return answer;
    }));
}

// ---- Deletion ---- //

QStringList Leftovers::known(const QStringList &paths) const
{
    QStringList known;
    for (const QVariant &item : m_items + m_residues)
        if (const QString path = item.toMap()[u"path"_s].toString(); paths.contains(path) && !known.contains(path))
            known << path;
    return known;
}

void Leftovers::plan(const QString &key, const QStringList &paths)
{
    if (m_store->status(key, {}) == "removing"_L1)
        m_plans[key] = known(paths);
}

void Leftovers::erase(const QStringList &paths)
{
    acknowledge();
    remove(known(paths));
}

void Leftovers::acknowledge()
{
    if (m_erasing > 0 || (m_freed < 0 && m_kept.isEmpty()))
        return;
    m_freed = -1;
    m_kept.clear();
    emit changed();
}

void Leftovers::remove(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    ++m_erasing;
    emit changed();
    using Result = std::pair<double, QStringList>;
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        const Result result = watcher->result();
        m_freed = std::max(0.0, m_freed) + result.first;
        m_kept += result.second;
        --m_erasing;
        m_residues.removeIf([](const QVariant &item) { return !QFileInfo::exists(item.toMap()[u"path"_s].toString()); });
        emit changed();
    });
    watcher->setFuture(QtConcurrent::run([paths, kept = QStringList { m_store->flake() }] {
        Result result;
        for (const QString &path : paths) {
            if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink())
                continue;
            // Checked again: a rebuild ran since the search.
            const double size = sizeOf(path);
            if (allowed(path, kept) && (QFileInfo(path).isDir() ? removeFolder(path) : QFile::remove(path)))
                result.first += size;
            else
                result.second << u'~' + path.mid(QDir::homePath().size());
        }
        return result;
    }));
}
