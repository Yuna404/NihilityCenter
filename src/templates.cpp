#include "templates.h"

#include "configtext.h"
#include "desktop.h"
#include "markdown.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtConcurrentRun>

#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

bool save(const QString &path, const QByteArray &data)
{
    QSaveFile file(path);
    return QDir().mkpath(QFileInfo(path).path()) && file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

QByteArray content(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Changes when one file of the template changes.
QByteArray mark(const TemplateFile::App &app)
{
    QMap<QString, QByteArray> files;
    for (QDirIterator it(app.folder, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories); it.hasNext();)
        if (const QString path = it.next(); !path.contains(u"/README"_s))
            files[path.mid(app.folder.size())] = content(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (auto it = files.cbegin(); it != files.cend(); ++it)
        hash.addData(it.key().toUtf8() + '\0' + QByteArray::number(it.value().size()) + '\0' + it.value());
    return hash.result().toHex();
}

QString simple(const QString &name)
{
    QString text;
    for (const QChar letter : name.toLower())
        if (letter.isLetterOrNumber())
            text += letter;
    return text;
}

// The installed applications, by all the names they have, with their icon.
QHash<QString, QString> installed()
{
    // The surest names first: its file, then what it says, then its program.
    QList<std::pair<QString, QString>> names[3];
    for (const QString &folder : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        for (const QString &file : QDir(folder).entryList({ u"*.desktop"_s }, QDir::Files)) {
            const QMap<QString, QString> entry = readDesktop(folder + u'/' + file);
            if (entry.value(u"Hidden"_s) == "true"_L1)
                continue;
            const QString id = file.chopped(8);
            const QString icon = entry.value(u"Icon"_s, id);
            const QString command = entry.value(u"Exec"_s);
            names[0].emplaceBack(id, icon);
            for (const QString &name : { id.section(u'.', -1), entry.value(u"Name"_s), entry.value(u"StartupWMClass"_s) })
                names[1].emplaceBack(name, icon);
            // "steam steam://rungameid/1": the shortcut of a game is not its launcher.
            if (const QString program = QFileInfo(command.section(u' ', 0, 0).remove(u'"')).fileName(); program != "flatpak"_L1 && program != "env"_L1 && !command.contains("://"_L1))
                names[2].emplaceBack(program, icon);
        }
    QHash<QString, QString> found;
    for (const auto &list : names)
        for (const auto &[name, icon] : list)
            if (const QString text = simple(name); !text.isEmpty() && !found.contains(text))
                found.insert(text, icon);
    return found;
}

// The names under which an application can be installed: its own, and the ones of the folders where its colors go.
QStringList names(const TemplateFile::App &app)
{
    QStringList list { app.id, app.name };
    static const QRegularExpression folder(u"^(?:\\$XDG_CONFIG_HOME|~/\\.config)/([^/]+)/"_s);
    static const QRegularExpression flatpak(u"^~/\\.var/app/([^/]+)"_s);
    for (const TemplateFile::Entry &entry : app.entries)
        for (const QString &path : entry.outputs + QStringList { entry.needs })
            for (const QRegularExpression &shape : { folder, flatpak })
                if (const QString name = shape.match(path).captured(1); !name.isEmpty() && !name.startsWith("gtk-"_L1))
                    list << name;
    list.removeDuplicates();
    return list;
}

QString shellFolder(QLatin1StringView name)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u'/' + name;
}

// Colors for a try, in the shape that DankMaterialShell gives to matugen.
QByteArray sample()
{
    QJsonObject colors;
    for (int i = 0; i < 16; ++i) {
        const QJsonObject color { { u"hex"_s, u"#7b5cff"_s }, { u"rgb"_s, u"rgb(123, 92, 255)"_s } };
        colors[u"color%1"_s.arg(i)] = QJsonObject { { u"dark"_s, color }, { u"light"_s, color }, { u"default"_s, color } };
    }
    return QJsonDocument(QJsonObject { { u"dank16"_s, colors }, { u"image"_s, u"/none"_s } }).toJson(QJsonDocument::Compact);
}

// One template that matugen refuses would stop the colors of the whole desktop: it is tried alone first, without its commands.
bool accepted(const QByteArray &table, const QMap<QString, QByteArray> &files, const QString &target)
{
    const QString program = QStandardPaths::findExecutable(u"matugen"_s);
    if (program.isEmpty())
        return true;
    const QTemporaryDir folder;
    for (auto it = files.cbegin(); it != files.cend(); ++it)
        if (it.key().startsWith("nihility/in-"_L1) && !save(folder.filePath(it.key()), it.value()))
            return false;
    QString text = QString::fromUtf8(table);
    static const QRegularExpression hook(u"^post_hook = .*$"_s, QRegularExpression::MultilineOption);
    text.remove(hook);
    const QString home = QDir::homePath() + u'/';
    text.replace((target.startsWith(home) ? u"~/"_s + target.mid(home.size()) : target) + u"/nihility/"_s, folder.path() + u"/nihility/"_s);
    if (!save(folder.filePath(u"config.toml"_s), "[config]\n" + text.toUtf8()))
        return false;
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(program, { u"color"_s, u"hex"_s, u"#7b5cff"_s, u"-m"_s, u"dark"_s, u"-c"_s, folder.filePath(u"config.toml"_s), u"--import-json-string"_s, QString::fromUtf8(sample()) });
    return process.waitForFinished(20000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

// Where Noctalia keeps its list and the templates that are on.
QString nativeFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/noctalia/community-templates"_s;
}

bool tell(const QStringList &arguments, QString *answer)
{
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(u"noctalia"_s, QStringList { u"msg"_s } + arguments);
    const bool good = process.waitForFinished(5000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    *answer = QString::fromUtf8(process.readAll()).trimmed();
    return good;
}

// A setting of the templates of Noctalia: empty when it was never written, nothing when Noctalia does not answer.
std::optional<QVariant> setting(const QString &name)
{
    QString answer;
    if (tell({ u"config-get"_s, u"theme.templates."_s + name }, &answer))
        return ConfigText::Toml::read(answer);
    return answer.contains("path not found"_L1) ? std::optional(QVariant()) : std::nullopt;
}

} // namespace

QString Templates::Place::file(const QString &key) const
{
    return shell == "dms"_L1 ? folder + u"/dms/configs/nihility-"_s + key + u".toml"_s : folder + u"/nihility-"_s + key + u".toml"_s;
}

Templates::Place Templates::place(const QString &shell)
{
    return { shell, shellFolder(shell == "dms"_L1 ? "matugen"_L1 : "noctalia"_L1) };
}

QString Templates::Source::folder() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/nihility-center/templates/"_s + id + u'-' + (commit.isEmpty() ? u"latest"_s : commit);
}

bool Templates::Source::ready() const
{
    const QFileInfo done(folder() + u"/.nihility"_s);
    // Without a chosen commit, the project is read again from time to time.
    return done.exists() && (!commit.isEmpty() || done.lastModified().secsTo(QDateTime::currentDateTime()) < 3600);
}

Templates::Templates(QObject *parent)
    : QObject(parent)
    , m_shell(running())
    , m_place(place(m_shell))
{
    QFile file(u":/qt/qml/NihilityCenter/data/templates.json"_s);
    if (file.open(QIODevice::ReadOnly))
        for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).array()) {
            Source source { value["id"_L1].toString(), value["project"_L1].toString(), value["commit"_L1].toString(), !m_shell.isEmpty() && value["native"_L1].toString() == m_shell };
            const QJsonObject looks = value["looks"_L1].toObject();
            for (auto it = looks.begin(); it != looks.end(); ++it)
                source.looks[it.key()] = it->toString();
            m_sources << source;
        }
    m_network.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    // Several clicks, one new set of colors.
    m_settle.setSingleShot(true);
    m_settle.setInterval(1200);
    connect(&m_settle, &QTimer::timeout, this, &Templates::refreshColors);
}

// The shell of this session: the one that runs, or the only one that is installed.
QString Templates::running()
{
    QString found;
    for (const QString &number : QDir(u"/proc"_s).entryList({ u"[0-9]*"_s }, QDir::Dirs)) {
        const QString folder = u"/proc/"_s + number;
        if (QFileInfo(folder).ownerId() != ::getuid())
            continue;
        // Nix hides the program behind another one: ".dms-wrapped".
        const QString name = QString::fromUtf8(content(folder + u"/comm"_s)).trimmed();
        if (name == "dms"_L1 || name.startsWith(".dms-w"_L1))
            return u"dms"_s;
        if (name == "noctalia"_L1 || name.startsWith(".noctalia-w"_L1))
            found = u"noctalia"_s;
    }
    if (!found.isEmpty())
        return found;
    const bool dms = !QStandardPaths::findExecutable(u"dms"_s).isEmpty();
    const bool noctalia = !QStandardPaths::findExecutable(u"noctalia"_s).isEmpty();
    return dms ? u"dms"_s : noctalia ? u"noctalia"_s : QString();
}

// ---- List ---- //

void Templates::load()
{
    if (m_shell.isEmpty() || m_state == "loading"_L1 || !m_busy.isEmpty())
        return;
    m_problem.clear();
    m_offline = false;
    m_missing.clear();
    for (const Source &source : std::as_const(m_sources))
        if (!source.ready())
            m_missing << source;
    if (m_state != "ready"_L1 || !m_missing.isEmpty())
        m_state = u"loading"_s;
    emit changed();
    fetch();
}

void Templates::fetch()
{
    if (m_missing.isEmpty()) {
        read();
        return;
    }
    const Source source = m_missing.takeFirst();
    QNetworkRequest request(QUrl(u"https://codeload.github.com/"_s + source.project + u"/tar.gz/"_s + (source.commit.isEmpty() ? u"HEAD"_s : source.commit)));
    request.setHeader(QNetworkRequest::UserAgentHeader, u"nihility-center"_s);
    request.setTransferTimeout(30000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received) {
        if (received > 200 << 20)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, source] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError)
            unpack(source, reply->readAll());
        else {
            m_offline = true;
            fetch();
        }
    });
}

// Without the pictures: they are most of the project.
void Templates::unpack(const Source &source, const QByteArray &archive)
{
    auto *watcher = new QFutureWatcher<bool>(this);
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher] {
        watcher->deleteLater();
        m_offline = m_offline || !watcher->result();
        fetch();
    });
    watcher->setFuture(QtConcurrent::run([source, archive] {
        const QString folder = source.folder();
        const QString fresh = folder + u".new"_s;
        if (!removeFolder(fresh) || !QDir().mkpath(fresh))
            return false;
        QProcess tar;
        tar.start(u"tar"_s, { u"-xzf"_s, u"-"_s, u"-C"_s, fresh, u"--strip-components=1"_s, u"--no-same-owner"_s, u"--exclude=*.png"_s, u"--exclude=*.jpg"_s, u"--exclude=*.webp"_s, u"--exclude=*.gif"_s });
        if (!tar.waitForStarted(5000))
            return false;
        tar.write(archive);
        tar.closeWriteChannel();
        if (!tar.waitForFinished(60000) || tar.exitCode() != 0 || !save(fresh + u"/.nihility"_s, "1\n")) {
            removeFolder(fresh);
            return false;
        }
        // The versions of before are not used anymore: what is on has its own copy.
        const QDir parent(QFileInfo(folder).path());
        for (const QString &old : parent.entryList({ source.id + u"-*"_s }, QDir::Dirs))
            if (parent.filePath(old) != fresh)
                removeFolder(parent.filePath(old));
        return QDir().rename(fresh, folder);
    }));
}

void Templates::read()
{
    auto *watcher = new QFutureWatcher<Known>(this);
    connect(watcher, &QFutureWatcher<Known>::finished, this, [this, watcher] {
        watcher->deleteLater();
        const Known known = watcher->result();
        m_known = known.apps;
        m_apps = known.list;
        m_state = m_offline ? u"offline"_s : u"ready"_s;
        if (known.closed && m_problem.isEmpty())
            m_problem = u"closed"_s;
        emit changed();
    });
    watcher->setFuture(QtConcurrent::run(&Templates::look, m_sources, m_place));
}

Templates::Known Templates::look(const QList<Source> &sources, const Place &place)
{
    Known known;
    const bool dms = place.shell == "dms"_L1;
    const QHash<QString, QString> here = installed();

    // What the person, or another program, already writes with the same shell.
    QSet<QString> taken;
    const QDir configs(dms ? place.folder + u"/dms/configs"_s : place.folder);
    QStringList files;
    for (const QString &file : configs.entryList({ u"*.toml"_s }, QDir::Files))
        if (!file.startsWith("nihility-"_L1))
            files << configs.filePath(file);
    if (dms)
        files << place.folder + u"/config.toml"_s;
    for (const QString &file : std::as_const(files))
    {
        const QString text = ConfigText::readText(file);
        for (const QString &output : TemplateFile::outputs(text, place.folder))
            taken << output;
        // One can also copy its file further by a command: its name tells.
        static const QRegularExpression user(u"^\\s*\\[theme\\.templates\\.user\\.\"?([A-Za-z0-9_-]+)\"?\\]"_s, QRegularExpression::MultilineOption);
        for (auto it = user.globalMatch(text); it.hasNext();)
            taken << u"name:"_s + it.next().captured(1);
    }

    // DankMaterialShell colors these ones by itself.
    static const QSet<QString> own { u"discord"_s, u"neovim"_s, u"vscode"_s, u"antigravity"_s, u"zed"_s, u"zen-browser"_s, u"pywalfox"_s, u"fcitx5"_s };

    // What Noctalia turned on, and what it can turn on.
    QStringList chosenOnes;
    QSet<QString> offered;
    if (std::ranges::any_of(sources, &Source::native)) {
        const std::optional<QStringList> answer = chosen();
        known.closed = !answer;
        chosenOnes = answer.value_or(QStringList());
        const QJsonDocument catalog = QJsonDocument::fromJson(content(nativeFolder() + u"/catalog.json"_s));
        for (const QJsonValue &one : catalog.isArray() ? catalog.array() : catalog["templates"_L1].toArray())
            offered << one["name"_L1].toString(one["id"_L1].toString());
    }

    QSet<QString> seen;
    for (const Source &source : sources)
        for (const QString &name : QDir(source.folder()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            const TemplateFile::App app = TemplateFile::read(source.folder() + u'/' + name);
            if (!app.valid())
                continue;
            const QString key = source.id + u'-' + app.id;
            const bool on = source.native ? chosenOnes.contains(app.id) : QFileInfo::exists(place.file(key));
            if (source.native && !on && !offered.isEmpty() && !offered.contains(app.id))
                continue;
            seen << key;
            QStringList unknown;
            TemplateFile::build(app, key, place.target(key), dms, &unknown);

            bool mine = taken.contains(u"name:"_s + app.id);
            for (const TemplateFile::Entry &entry : app.entries)
                for (const QString &output : entry.outputs)
                    mine = mine || taken.contains(QDir::cleanPath(TemplateFile::resolve(output, place.target(key))));
            const QString status = dms && own.contains(app.id) && !unknown.isEmpty() ? u"shell"_s : !unknown.isEmpty() ? u"cannot"_s : mine && !(source.native && on) ? u"mine"_s : dms && own.contains(app.id) ? u"also"_s : QString();

            QString icon;
            bool present = false;
            const QStringList spelled = names(app);
            const QString look = source.looks.value(app.id);
            const bool site = look.startsWith("https://"_L1);
            for (const QString &one : spelled) {
                present = present || here.contains(simple(one)) || !QStandardPaths::findExecutable(one).isEmpty();
                if (icon.isEmpty())
                    icon = here.value(simple(one));
            }
            for (const TemplateFile::Entry &entry : app.entries)
                present = present || (!entry.needs.isEmpty() && QFileInfo::exists(TemplateFile::resolve(entry.needs, app.folder)));

            // What the scripts of many templates need, and that NixOS does not have by itself.
            QStringList missing;
            const QString commands = app.commands().join(u'\n');
            QString code = commands;
            static const QRegularExpression script(u"\\{\\{\\s*config_dir\\s*\\}\\}/([A-Za-z0-9._/-]+)"_s);
            for (auto it = script.globalMatch(commands); it.hasNext();)
                code += ConfigText::readText(app.folder + u'/' + it.next().captured(1));
            for (const QString &program : { u"python3"_s, u"jq"_s })
                if (QRegularExpression(u"(^|[\\s;&|(])"_s + program + u"\\s"_s, QRegularExpression::MultilineOption).match(code).hasMatch() && QStandardPaths::findExecutable(program).isEmpty())
                    missing << program;

            const bool undo = std::ranges::any_of(app.entries, [](const TemplateFile::Entry &entry) { return !entry.undo.isEmpty(); });
            known.apps.insert(key, app);
            known.list << QVariantMap { { u"key"_s, key }, { u"name"_s, app.name }, { u"icon"_s, icon }, { u"category"_s, app.category }, { u"on"_s, on }, { u"here"_s, present || on },
                { u"status"_s, status }, { u"scripts"_s, !commands.isEmpty() }, { u"undo"_s, undo }, { u"missing"_s, missing.join(u", "_s) },
                { u"native"_s, source.native },
                { u"names"_s, look.isEmpty() || site ? spelled : QStringList { look } + spelled }, { u"site"_s, site ? look : QString() },
                { u"stale"_s, on && !source.native && content(place.target(key) + u"/nihility/version"_s) != mark(app) } };
        }

    // One that left its project still has to be turned off.
    for (const Source &source : sources)
        for (const QString &id : source.native ? chosenOnes : QStringList())
            if (const QString key = source.id + u'-' + id; !seen.contains(key))
                known.list << QVariantMap { { u"key"_s, key }, { u"name"_s, id }, { u"on"_s, true }, { u"here"_s, true }, { u"undo"_s, true }, { u"native"_s, true } };
    for (const QString &file : configs.entryList({ u"nihility-*.toml"_s }, QDir::Files))
        if (const QString key = file.mid(9).chopped(5); !seen.contains(key) && QFileInfo(place.target(key)).isDir())
            known.list << QVariantMap { { u"key"_s, key }, { u"name"_s, key.section(u'-', 1) }, { u"on"_s, true }, { u"here"_s, true }, { u"undo"_s, true } };

    std::sort(known.list.begin(), known.list.end(), [](const QVariant &one, const QVariant &other) {
        return one.toMap()[u"name"_s].toString().localeAwareCompare(other.toMap()[u"name"_s].toString()) < 0;
    });
    return known;
}

QString Templates::scripts(const QString &key) const
{
    TemplateFile::App app = m_known.value(key);
    // Noctalia follows the newest version: what it really runs is in its own folder.
    if (isNative(key))
        if (const TemplateFile::App real = TemplateFile::read(nativeFolder() + u'/' + app.id); real.valid())
            app = real;
    const QString commands = app.commands().join(u'\n');
    QStringList parts { commands };
    static const QRegularExpression script(u"\\{\\{\\s*config_dir\\s*\\}\\}/([A-Za-z0-9._/-]+)"_s);
    QSet<QString> seen;
    for (auto it = script.globalMatch(commands); it.hasNext();)
        if (const QString name = it.next().captured(1); !seen.contains(name) && !name.contains(u".."_s)) {
            seen << name;
            parts << u"# ---- "_s + name + u" ---- #\n"_s + ConfigText::readText(app.folder + u'/' + name);
        }
    return parts.join(u"\n\n"_s).trimmed();
}

QString Templates::help(const QString &key) const
{
    static const QRegularExpression title(u"^#[^\\n]*\\n"_s); // the window has its own, and a button for GitHub
    return plainMarkdown(ConfigText::readText(m_known.value(key).folder + u"/README.md"_s).remove(title));
}

QString Templates::page(const QString &key) const
{
    for (const Source &source : m_sources)
        if (m_known.contains(key) && key.startsWith(source.id + u'-'))
            return u"https://github.com/"_s + source.project + u"/tree/"_s + (source.commit.isEmpty() || source.native ? u"HEAD"_s : source.commit) + u'/' + m_known.value(key).id;
    return {};
}

void Templates::openShellSettings() const
{
    if (m_shell == "noctalia"_L1)
        QProcess::startDetached(u"noctalia"_s, { u"msg"_s, u"settings-open"_s, u"templates"_s });
}

void Templates::openWallpapers() const
{
    if (m_shell == "noctalia"_L1)
        QProcess::startDetached(u"noctalia"_s, { u"msg"_s, u"panel-open"_s, u"wallpaper"_s });
    else if (m_shell == "dms"_L1)
        QProcess::startDetached(u"dms"_s, { u"ipc"_s, u"call"_s, u"dash"_s, u"open"_s, u"wallpaper"_s });
}

// ---- Changes ---- //

bool Templates::isNative(const QString &key) const
{
    return std::ranges::any_of(m_sources, [&key](const Source &source) { return source.native && key.startsWith(source.id + u'-'); });
}

std::optional<QStringList> Templates::chosen()
{
    const std::optional<QVariant> on = setting(u"enable_community_templates"_s);
    const std::optional<QVariant> ids = on ? setting(u"community_ids"_s) : std::nullopt;
    if (!ids)
        return std::nullopt;
    return on->isValid() && !on->toBool() ? QStringList() : ids->toStringList();
}

QString Templates::choose(const QString &id, bool on)
{
    // Asked again: it can have changed since the page was opened.
    std::optional<QStringList> ids = chosen();
    if (!ids)
        return u"closed"_s;
    ids->removeAll(id);
    if (on)
        *ids << id;
    QStringList quoted;
    for (const QString &one : std::as_const(*ids))
        quoted << ConfigText::quoted(one);
    // The list first: when they were all off, the ones of before do not come back by surprise.
    for (const auto &[name, value] : { std::pair { u"community_ids"_s, u'[' + quoted.join(u", "_s) + u']' }, std::pair { u"enable_community_templates"_s, u"true"_s } }) {
        if (!on && name.startsWith(u'e'))
            break;
        QString answer;
        if (!tell({ u"config-set"_s, u"theme.templates."_s + name, value }, &answer))
            return u"write"_s;
    }
    return {};
}

void Templates::turnOn(const QString &key)
{
    if (isNative(key)) {
        change(key, [id = m_known.value(key).id] { return id.isEmpty() ? u"refused"_s : choose(id, true); });
        return;
    }
    if (const TemplateFile::App app = m_known.value(key); app.valid())
        change(key, [place = m_place, key, app] { return put(place, key, app); });
}

void Templates::turnOff(const QString &key)
{
    if (isNative(key)) {
        change(key, [id = key.section(u'-', 1)] { return choose(id, false); });
        return;
    }
    change(key, [place = m_place, key] { return remove(place, key); });
}

void Templates::change(const QString &key, const std::function<QString()> &job)
{
    if (!m_busy.isEmpty() || m_state == "loading"_L1)
        return;
    m_busy = key;
    m_problem.clear();
    emit changed();
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, key] {
        watcher->deleteLater();
        m_busy.clear();
        m_problem = watcher->result();
        // Noctalia writes the colors by itself when its own list changes.
        if (!isNative(key) && (m_problem.isEmpty() || m_problem == "undo"_L1))
            m_settle.start();
        read();
    });
    watcher->setFuture(QtConcurrent::run(job));
}

QString Templates::put(const Place &place, const QString &key, const TemplateFile::App &app)
{
    const bool dms = place.shell == "dms"_L1;
    const QString target = place.target(key);
    // A folder that NixOS writes itself.
    const QFileInfo folder(place.folder);
    if (folder.exists() && (!folder.isWritable() || folder.canonicalFilePath().startsWith("/nix/store/"_L1)))
        return u"locked"_s;
    QStringList unknown;
    QMap<QString, QByteArray> files = TemplateFile::build(app, key, target, dms, &unknown);
    const QByteArray table = files.take(QString());
    if (!unknown.isEmpty() || (dms && !accepted(table, files, target)))
        return u"refused"_s;

    // The file of the shell comes last: it never asks for something that is not there. What was kept of the old files stays.
    const bool fresh = !QFileInfo::exists(target);
    files[u"nihility/version"_s] = mark(app);
    QByteArray undo;
    for (const TemplateFile::Entry &entry : app.entries)
        if (!entry.undo.isEmpty())
            // Each one runs, even after another one failed.
            undo += "bash -c '"_ba + QString(entry.undo).replace(QRegularExpression(u"\\{\\{\\s*config_dir\\s*\\}\\}"_s), target).replace(u'\'', "'\\''"_L1).toUtf8() + "' < /dev/null || bad=1\n";
    files[u"nihility/undo.sh"_s] = undo.isEmpty() ? undo : "bad=0\n" + undo + "exit $bad\n";
    bool good = true;
    for (auto it = files.cbegin(); it != files.cend() && good; ++it)
        good = save(target + u'/' + it.key(), it.value());
    if (good && save(place.file(key), table))
        return {};
    if (fresh)
        removeFolder(target);
    return u"write"_s;
}

QString Templates::remove(const Place &place, const QString &key)
{
    const QString target = place.target(key);
    static const QRegularExpression safe(u"^[A-Za-z0-9_][A-Za-z0-9._-]*$"_s);
    if (!safe.match(key).hasMatch())
        return u"write"_s;
    if (const QString file = place.file(key); QFileInfo::exists(file) && !QFile::remove(file))
        return u"locked"_s;

    bool undone = true;
    if (QFileInfo(target + u"/nihility/undo.sh"_s).size() > 0) {
        QProcess process;
        process.setWorkingDirectory(target);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start(u"bash"_s, { u"nihility/undo.sh"_s });
        undone = process.waitForFinished(30000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    }
    // The files that were there before come back.
    const QStringList known = QString::fromUtf8(content(target + u"/nihility/known"_s)).split(u'\n', Qt::SkipEmptyParts);
    for (qsizetype i = 0; i < known.size(); ++i) {
        const QString before = target + u"/nihility/before-%1"_s.arg(i);
        const QString real = QFileInfo(known[i]).canonicalFilePath(); // a link stays a link
        if (QFileInfo(before).isFile() && !save(real.isEmpty() ? known[i] : real, content(before)))
            undone = false;
    }
    if (!undone)
        return u"undo"_s; // its folder stays, with the old files
    return removeFolder(target) ? QString() : u"write"_s;
}

// Asks the shell to write its colors again. Without an answer, they come with the next wallpaper.
void Templates::refreshColors()
{
    m_waits = false;
    const auto ask = [this](const QString &program, const QStringList &arguments, const std::function<void(const QString &)> &done) {
        auto *process = new QProcess(this);
        connect(process, &QProcess::finished, this, [this, process, done](int code) {
            process->deleteLater();
            if (code == 0)
                done(QString::fromUtf8(process->readAllStandardOutput()).trimmed());
            else {
                m_waits = true;
                emit changed();
            }
        });
        connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            process->deleteLater();
            m_waits = true;
            emit changed();
        });
        process->start(program, arguments);
    };
    if (m_shell == "noctalia"_L1) {
        ask(u"noctalia"_s, { u"msg"_s, u"templates-apply"_s }, [](const QString &) { });
        return;
    }
    // Choosing the mode that is already there writes the colors again. With the automatic mode, it would turn it off.
    for (const auto name : { "dms"_L1, "DankMaterialShell"_L1 })
        if (QJsonDocument::fromJson(content(shellFolder(name) + u"/settings.json"_s)).object()["matugenSmartMode"_L1].toBool()) {
            m_waits = true;
            emit changed();
            return;
        }
    ask(u"dms"_s, { u"ipc"_s, u"call"_s, u"theme"_s, u"getMode"_s }, [ask](const QString &mode) {
        if (mode == "dark"_L1 || mode == "light"_L1)
            ask(u"dms"_s, { u"ipc"_s, u"call"_s, u"theme"_s, mode }, [](const QString &) { });
    });
}
