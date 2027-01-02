#include "flakes.h"
#include "catalog.h"
#include "flakefile.h"
#include "forge.h"

#include <QCollator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSysInfo>
#include <QUrlQuery>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace {

QString systemName()
{
    return QSysInfo::currentCpuArchitecture() == "arm64"_L1 ? u"aarch64-linux"_s : u"x86_64-linux"_s;
}

// The settings of a flake, like other download servers, are never accepted here.
const QStringList nixOptions { u"--extra-experimental-features"_s, u"nix-command flakes"_s, u"--no-accept-flake-config"_s };
const QStringList evalOptions { u"eval"_s, u"--json"_s, u"--no-write-lock-file"_s, u"--option"_s, u"allow-import-from-derivation"_s, u"false"_s, u"--expr"_s };

// Shared by both questions to Nix, for a "flake" that is already defined.
const QString nixHelpers = u"text = value: let r = builtins.tryEval value; in "
                            "if r.success && builtins.isString r.value then builtins.unsafeDiscardStringContext r.value else \"\"; "
                            "settings = (import (flake.outPath + \"/flake.nix\")).nixConfig or { }; "
                            "list = n: builtins.toString (settings.${n} or [ ]) + \" \"; "
                            "caches = builtins.concatStringsSep \"\" (map list [ \"substituters\" \"extra-substituters\" \"trusted-public-keys\" \"extra-trusted-public-keys\" ]); "_s;

} // namespace

Flakes::Flakes(QObject *parent)
    : QObject(parent)
{
}

Flakes::~Flakes()
{
    cancelSettings();
    close();
}

// ---- Read ---- //

QString Flakes::address(const QString &text)
{
    // GitLab and Codeberg: the repository ends the link, or "/-/tree/…" and "/src/branch/…" follow it.
    static const QRegularExpression elsewhere(u"^(?:(gitlab|codeberg):|(?:(?:git\\+)?https?://)?(?:www\\.)?(gitlab\\.com|codeberg\\.org)/)([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+?)(?:\\.git)?"
                                              "(?:/(?:(?:-/)?tree/|src/(?:branch|tag|commit)/)?([A-Za-z0-9_.-]+)((?:/[A-Za-z0-9_-][A-Za-z0-9_.-]*)*))?/?(?:[?#].*)?$"_s);
    static const QRegularExpression link(u"^(?:github:|(?:(?:git\\+)?https?://)?(?:www\\.)?github\\.com/)?([A-Za-z0-9-]+)/([A-Za-z0-9_.-]+?)(?:\\.git)?"
                                         "(?:/(?:tree/)?([A-Za-z0-9_.-]+)((?:/[A-Za-z0-9_-][A-Za-z0-9_.-]*)*))?/?(?:[?#].*)?$"_s);
    static const QRegularExpression inside(u"^[^#]*[?&]dir=([A-Za-z0-9_-][A-Za-z0-9_.-]*(?:/[A-Za-z0-9_-][A-Za-z0-9_.-]*)*)(?:[&#]|$)"_s);
    const QString whole = text.trimmed();
    const QRegularExpressionMatch other = elsewhere.match(whole);
    const QRegularExpressionMatch match = other.hasMatch() ? other : link.match(whole);
    if (!match.hasMatch())
        return {};
    const QString forge = !other.hasMatch() ? u"github"_s
        : !other.captured(1).isEmpty() ? other.captured(1)
        : other.captured(2).section(u'.', 0, 0);
    const int first = other.hasMatch() ? 3 : 1; // the group of the owner
    // "/issues", "/releases" and the other pages are not versions.
    const bool version = !match.captured(first + 2).isEmpty()
        && (whole.contains("/tree/"_L1) || whole.contains("/src/"_L1) || whole.startsWith(forge + u':'));
    // A group inside a group of GitLab is not supported: refused, not read as another project.
    if (forge != "github"_L1 && !version && !match.captured(first + 2).isEmpty())
        return {};
    // flake.nix can be in a folder: "/tree/main/nix" or "?dir=nix".
    const QString folder = version && !match.captured(first + 3).isEmpty() ? match.captured(first + 3).mid(1) : inside.match(whole).captured(1);
    return forge + u':' + match.captured(first) + u'/' + match.captured(first + 1) + (version ? u'/' + match.captured(first + 2) : QString())
        + (folder.isEmpty() ? QString() : u"?dir="_s + folder);
}

// The link of flake.nix on its forge.
QString Flakes::file(const QString &project, const QString &version) const
{
    return Forge::raw(project, version, (m_folder.isEmpty() ? QString() : m_folder + u'/') + u"flake.nix"_s);
}

void Flakes::read(const QString &text)
{
    close();
    const QString whole = address(text);
    const QString flake = whole.section(u'?', 0, 0);
    m_folder = whole.section(u"?dir="_s, 1);
    if (flake.isEmpty()) {
        setState(u"failed"_s, u"address"_s);
        return;
    }
    m_found = { { u"project"_s, Forge::project(flake.section(u'/', 0, 1)) } };
    setState(u"reading"_s);
    // Asked first: Nix downloads the whole project before it says that it is not a flake.
    const QString version = flake.section(u'/', 2);
    m_reference = version;
    if (m_channelsOf != m_found[u"project"_s].toString()) {
        m_channelsOf.clear();
        m_usual.clear();
        m_references.clear();
        m_channels.clear();
    }
    emit channelsChanged();
    QNetworkRequest request(QUrl(file(m_found[u"project"_s].toString(), version.isEmpty() ? u"HEAD"_s : version)));
    request.setTransferTimeout(15000);
    m_check = m_network.head(request);
    connect(m_check, &QNetworkReply::finished, this, [this, flake, check = m_check.data()] {
        check->deleteLater();
        if (check != m_check)
            return;
        m_check = nullptr;
        if (check->error() == QNetworkReply::NoError)
            readAll(flake);
        else if (check->error() == QNetworkReply::ContentNotFoundError && m_folder.isEmpty())
            findFolder(flake);
        else {
            const int code = check->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            setState(u"failed"_s, check->error() == QNetworkReply::ContentNotFoundError ? u"no-flake"_s : code == 429 ? u"github"_s : u"network"_s);
        }
    });
}

void Flakes::readAll(const QString &flake)
{
    readChannels(Forge::project(flake.section(u'/', 0, 1)));
    readVersion(flake + (m_folder.isEmpty() ? QString() : u"?dir="_s + m_folder));
}

// Some projects keep flake.nix in a folder, like "nix".
void Flakes::findFolder(const QString &flake)
{
    const QString version = flake.section(u'/', 2);
    QNetworkRequest request(Forge::tree(m_found[u"project"_s].toString(), version.isEmpty() ? u"HEAD"_s : version));
    request.setHeader(QNetworkRequest::UserAgentHeader, u"nihility-center"_s);
    request.setTransferTimeout(15000);
    m_check = m_network.get(request);
    connect(m_check, &QNetworkReply::finished, this, [this, flake, check = m_check.data()] {
        check->deleteLater();
        if (check != m_check)
            return;
        m_check = nullptr;
        const int code = check->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        static const QRegularExpression sample(u"(^|/)(templates?|examples?|tests?)/"_s);
        QStringList folders;
        const QJsonDocument answer = QJsonDocument::fromJson(check->readAll());
        for (const QJsonValue &item : answer.isArray() ? answer.array() : answer["tree"_L1].toArray())
            if (const QString path = item["path"_L1].toString(); path.endsWith("/flake.nix"_L1) && !path.contains(sample))
                folders << path.chopped(10);
        std::stable_sort(folders.begin(), folders.end(), [](const QString &a, const QString &b) { return a.size() < b.size(); });
        for (const QString &folder : std::as_const(folders)) {
            if (!address(flake + u"?dir="_s + folder).endsWith(u"?dir="_s + folder))
                continue;
            m_folder = folder;
            emit changed();
            readAll(flake);
            return;
        }
        setState(u"failed"_s, code == 403 || code == 429 ? u"github"_s : code == 0 ? u"network"_s : u"no-flake"_s);
    });
}

// ---- Settings ---- //

void Flakes::askSettings(const QString &key, const QString &folder, bool defaults)
{
    cancelSettings();
    const QString kind = key.section(u'#', 1).section(u'.', 0, 0);
    const Channel channel = readChannel(folder);
    QFile question(u":/qt/qml/NihilityCenter/data/options.nix"_s);
    if (!Store::validKey(key) || channel.locked.isEmpty() || (kind != "nixosModules"_L1 && channel.home.isEmpty()) || !question.open(QIODevice::ReadOnly)) {
        emit settingsRead(key, {}, false);
        return;
    }
    const auto version = [](QJsonObject locked) {
        locked.remove(u"dir"_s);
        return u"(builtins.fromJSON "_s + FlakeFile::quoted(QString::fromUtf8(QJsonDocument(locked).toJson(QJsonDocument::Compact))) + u')';
    };
    QString arguments = u"{ flake = "_s + Forge::opened(key.section(u':', 1).section(u'#', 0, 0)) + u"; kind = "_s + FlakeFile::quoted(kind)
        + u"; name = "_s + FlakeFile::quoted(key.section(u'#', 1).section(u'.', 1)) + u"; system = "_s + FlakeFile::quoted(systemName())
        + u"; nixpkgs = "_s + version(channel.locked) + (defaults ? u"; "_s : u"; defaults = false; "_s);
    if (!channel.home.isEmpty())
        arguments += u"homeManager = "_s + version(channel.home) + u"; "_s;

    auto *process = new QProcess(this);
    m_settings = process;
    process->setStandardInputFile(QProcess::nullDevice());
    connect(process, &QProcess::finished, this, [this, process, key, folder, defaults](int code) {
        process->deleteLater();
        if (process != m_settings)
            return;
        m_settings = nullptr;
        const QJsonDocument answer = QJsonDocument::fromJson(process->readAllStandardOutput());
        if (code == 0 && answer.isArray()) {
            emit settingsRead(key, answer.array().toVariantList(), true);
            return;
        }
        qWarning().noquote() << QString::fromUtf8(process->readAllStandardError()).right(2000);
        if (defaults)
            askSettings(key, folder, false);
        else
            emit settingsRead(key, {}, false);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, key](QProcess::ProcessError error) {
        if (process == m_settings && error == QProcess::FailedToStart) {
            cancelSettings();
            emit settingsRead(key, {}, false);
        }
    });
    process->start(u"nix"_s, nixOptions + evalOptions + QStringList { u'(' + QString::fromUtf8(question.readAll()) + u") "_s + arguments + u'}' });
}

void Flakes::cancelSettings()
{
    if (QProcess *process = m_settings) {
        m_settings = nullptr;
        process->disconnect(this);
        process->kill();
        process->waitForFinished(2000);
        process->deleteLater();
    }
}

// ---- Channels ---- //

// Git answers without the limit of the GitHub API.
void Flakes::readChannels(const QString &project)
{
    if (m_channelsOf == project)
        return;
    delete m_channelRound;
    m_channelRound = new QObject(this);
    m_channelsOf = project;
    auto *git = new QProcess(m_channelRound);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"GIT_TERMINAL_PROMPT"_s, u"0"_s);
    git->setProcessEnvironment(environment);
    git->setStandardInputFile(QProcess::nullDevice());
    connect(git, &QProcess::finished, m_channelRound, [this, git, project](int code) {
        git->deleteLater();
        if (code != 0) {
            m_channelsOf.clear(); // asked again the next time
            return;
        }
        // "ref: refs/heads/main<tab>HEAD", then "<commit><tab>refs/heads/stable"
        for (const QString &line : QString::fromUtf8(git->readAllStandardOutput()).split(u'\n')) {
            const QString name = line.section(u'\t', 1);
            if (line.startsWith("ref: refs/heads/"_L1))
                m_usual = line.section(u'\t', 0, 0).mid(16);
            else if (name.startsWith("refs/heads/"_L1))
                m_references << name.mid(11);
            // A numbered tag never gets an update, but some projects move "latest" or "stable".
            else if (name.startsWith("refs/tags/"_L1) && !name.contains(QRegularExpression(u"[0-9]"_s)))
                m_references << name.mid(10);
        }
        m_references.removeDuplicates();
        emit channelsChanged();
        QNetworkRequest request(QUrl(Forge::raw(project, u"HEAD"_s, u"README.md"_s)));
        request.setTransferTimeout(10000);
        QNetworkReply *reply = m_network.get(request);
        reply->setParent(m_channelRound);
        connect(reply, &QNetworkReply::finished, m_channelRound, [this, reply, project] {
            reply->deleteLater();
            addChannels(project, QString::fromUtf8(reply->readAll()));
        });
    });
    git->start(u"git"_s, { u"ls-remote"_s, u"--symref"_s, Forge::repository(project), u"HEAD"_s, u"refs/heads/*"_s, u"refs/tags/*"_s });
}

// Most branches are unfinished work: only the ones of the README and the usual names are offered.
void Flakes::addChannels(const QString &project, const QString &readme)
{
    static const QRegularExpression usual(u"^(stable|unstable|nightly|alpha|beta|canary|edge|dev|devel|develop|development|next|testing|latest|preview|lts|main|master)$"_s);
    static const QRegularExpression numbered(u"^((stable|release)[-_]v?[0-9.]+|v?[0-9]+(\\.[0-9]+)*\\.x)$"_s);
    const QRegularExpression written(QRegularExpression::escape(Forge::source(project)) + u"/([A-Za-z0-9_.-]+)"_s, QRegularExpression::CaseInsensitiveOption);
    QStringList names;
    for (const QRegularExpressionMatch &match : written.globalMatch(readme))
        names << match.captured(1);
    QStringList old = m_references.filter(numbered);
    QCollator order;
    order.setNumericMode(true);
    std::sort(old.begin(), old.end(), [&](const QString &a, const QString &b) { return order.compare(a, b) > 0; });
    names += m_references.filter(usual) + old.mid(0, 4);
    names.removeIf([this](const QString &name) { return name == m_usual || !m_references.contains(name); });
    names.removeDuplicates();
    // A branch without a flake.nix has nothing to install.
    for (const QString &name : std::as_const(names)) {
        QNetworkRequest request(QUrl(file(project, name)));
        request.setTransferTimeout(8000);
        QNetworkReply *reply = m_network.head(request);
        reply->setParent(m_channelRound);
        connect(reply, &QNetworkReply::finished, m_channelRound, [this, reply, name, names] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError)
                return;
            m_channels << name;
            std::sort(m_channels.begin(), m_channels.end(), [&](const QString &a, const QString &b) { return names.indexOf(a) < names.indexOf(b); });
            m_channels.removeOne(m_usual);
            m_channels.prepend(m_usual);
            emit channelsChanged();
        });
    }
}

void Flakes::readVersion(const QString &flake)
{
    // Nix only takes the archive of a commit on Codeberg, so git says which one first.
    if (flake.startsWith("codeberg:"_L1)) {
        const QString source = flake.section(u'?', 0, 0);
        const QString project = Forge::project(source.section(u'/', 0, 1));
        const QString wanted = source.section(u'/', 2);
        static const QRegularExpression commit(u"^[0-9a-f]{40}$"_s);
        if (commit.match(wanted).hasMatch()) {
            readPackages(project, wanted, QString());
            return;
        }
        m_process = new QProcess(this);
        m_process->setStandardInputFile(QProcess::nullDevice());
        connect(m_process, &QProcess::finished, this, [this, project, wanted, process = m_process.data()](int code) {
            process->deleteLater();
            if (process != m_process)
                return;
            m_process = nullptr;
            const QString version = code == 0 ? commitOf(QString::fromUtf8(process->readAllStandardOutput())) : QString();
            if (version.isEmpty())
                setState(u"failed"_s, u"read"_s);
            else
                readPackages(project, version, QString());
        });
        m_process->start(u"git"_s, QStringList { u"ls-remote"_s, Forge::repository(project) } + patterns(wanted));
        return;
    }
    const QString forge = flake.section(u':', 0, 0);
    run({ u"flake"_s, u"metadata"_s, u"--json"_s, u"--refresh"_s, u"--no-write-lock-file"_s, flake }, [this, forge](const QJsonObject &answer) {
        const QJsonObject locked = answer["locked"_L1].toObject();
        static const QRegularExpression commit(u"^[0-9a-f]{40}$"_s);
        const QString version = locked["rev"_L1].toString();
        if (!commit.match(version).hasMatch()) {
            setState(u"failed"_s, u"read"_s);
            return;
        }
        // The names of the forge, a renamed project gives its new one.
        readPackages(Forge::project(forge + u':' + locked["owner"_L1].toString() + u'/' + locked["repo"_L1].toString()), version, answer["description"_L1].toString());
    });
}

// Nix evaluates this without any access to the computer, and builds nothing.
void Flakes::readPackages(const QString &project, const QString &version, const QString &description)
{
    if (address(Forge::source(project)).isEmpty()) {
        setState(u"failed"_s, u"read"_s);
        return;
    }
    const QString flake = Forge::source(project) + u'/' + version + (m_folder.isEmpty() ? QString() : u"?dir="_s + m_folder);
    const QString question = u"let flake = %1; %3"
                             "in { inherit caches; "
                             "config = builtins.any (n: flake ? ${n}) [ \"nixosModules\" \"nixosModule\" \"homeModules\" \"homeManagerModules\" \"overlays\" ]; "
                             // shortcut: the other names are nearly always the same module. Show them all if one is missing.
                             "modules = builtins.concatMap (k: let set = flake.${k} or { }; in map (n: k + \".\" + n) (if set ? default then [ \"default\" ] else builtins.attrNames set)) "
                             "([ \"nixosModules\" ] ++ (if flake ? homeModules then [ \"homeModules\" ] else [ \"homeManagerModules\" ])); "
                             "packages = builtins.mapAttrs (n: p: { "
                             "name = text (p.pname or (builtins.parseDrvName p.name).name); "
                             "version = text (p.version or (builtins.parseDrvName p.name).version); "
                             "program = text (p.meta.mainProgram or \"\"); "
                             "description = text (p.meta.description or \"\"); "
                             "path = text p.outPath; }) (flake.packages.%2 or { }); }"_s.arg(Forge::opened(flake), systemName(), nixHelpers);
    run(evalOptions + QStringList { question },
        [this, project, version, description, flake](const QJsonObject &answer) {
            const QJsonObject packages = answer["packages"_L1].toObject();
            QStringList names = packages.keys();
            // The main one first. The same package often has several names.
            if (names.removeOne(u"default"_s))
                names.prepend(u"default"_s);
            QVariantList list;
            QSet<QString> paths;
            for (const QString &name : std::as_const(names)) {
                QVariantMap package = packages[name].toObject().toVariantMap();
                const QString path = package.take(u"path"_s).toString();
                const QString key = u"flake:"_s + flake + u'#' + name;
                // Without a path it cannot be built on this computer.
                if (path.isEmpty() || paths.contains(path) || !Store::validKey(key))
                    continue;
                paths.insert(path);
                package[u"key"_s] = key;
                package[u"attribute"_s] = name;
                list << package;
            }
            // The applications before the libraries and the tools of the author. Without any program name, nothing is known.
            const auto part = [](const QVariant &one) { return one.toMap()[u"program"_s].toString().isEmpty() && one.toMap()[u"attribute"_s] != u"default"_s; };
            std::stable_sort(list.begin(), list.end(), [&](const QVariant &a, const QVariant &b) { return !part(a) && part(b); });
            const bool named = std::any_of(list.cbegin(), list.cend(), [](const QVariant &one) { return !one.toMap()[u"program"_s].toString().isEmpty(); });
            const int parts = named ? int(std::count_if(list.cbegin(), list.cend(), part)) : 0;
            QStringList modules;
            for (const QJsonValue &name : answer["modules"_L1].toArray())
                if (const QString key = u"flake:"_s + flake + u'#' + name.toString(); Store::validKey(key))
                    modules << key;
            m_found = { { u"project"_s, project }, { u"folder"_s, m_folder }, { u"modules"_s, modules }, { u"parts"_s, parts }, { u"version"_s, version.left(7) }, { u"description"_s, description }, { u"packages"_s, list },
                { u"caches"_s, answer["caches"_L1].toString().split(u' ', Qt::SkipEmptyParts) } };
            // The application is there but it refuses to open: asked again alone, Nix says why.
            if (list.isEmpty() && modules.isEmpty() && !names.isEmpty())
                run(evalOptions + QStringList { u"{ path = "_s + Forge::opened(flake) + u".packages."_s + systemName() + u'.' + FlakeFile::quoted(names.first()) + u".outPath; }"_s },
                    [this](const QJsonObject &) { setState(u"failed"_s, u"empty"_s); });
            else if (list.isEmpty() && modules.isEmpty())
                setState(u"failed"_s, answer["config"_L1].toBool() ? u"config"_s : u"empty"_s);
            else
                setState(u"ready"_s);
        });
}

void Flakes::run(const QStringList &arguments, const std::function<void(const QJsonObject &)> &done)
{
    m_process = new QProcess(this);
    // No input: Nix cannot ask.
    m_process->setStandardInputFile(QProcess::nullDevice());
    connect(m_process, &QProcess::finished, this, [this, done, process = m_process.data()](int code) {
        process->deleteLater();
        if (process != m_process)
            return;
        m_process = nullptr;
        const QJsonDocument answer = QJsonDocument::fromJson(process->readAllStandardOutput());
        if (code == 0 && answer.isObject()) {
            done(answer.object());
            return;
        }
        const QString error = QString::fromUtf8(process->readAllStandardError());
        qWarning().noquote() << error.right(2000);
        setState(u"failed"_s,
            error.contains("HTTP error 404"_L1) ? u"no-flake"_s
                : error.contains("HTTP error 403"_L1) || error.contains("HTTP error 429"_L1) ? u"github"_s
                : error.contains("unable to download"_L1) || error.contains("resolve host"_L1) ? u"network"_s : u"read"_s,
            // The last error is the one of the author, the lines before only say where it happened.
            error.contains("error:"_L1) ? error.section(u"error:"_s, -1).simplified().left(600) : QString());
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, process = m_process.data()](QProcess::ProcessError error) {
        if (process == m_process && error == QProcess::FailedToStart) {
            process->deleteLater();
            m_process = nullptr;
            setState(u"failed"_s, u"read"_s);
        }
    });
    m_process->start(u"nix"_s, nixOptions + arguments);
}

void Flakes::close()
{
    if (QNetworkReply *check = m_check) {
        m_check = nullptr;
        check->abort();
    }
    if (QProcess *process = m_process) {
        m_process = nullptr;
        process->disconnect(this);
        process->kill();
        process->waitForFinished(2000);
        process->deleteLater();
    }
    m_found.clear();
    setState(u"idle"_s);
}

void Flakes::setState(const QString &state, const QString &problem, const QString &detail)
{
    m_state = state;
    m_problem = problem;
    m_detail = detail;
    emit changed();
}

// ---- Updates ---- //

void Flakes::checkUpdates(const QStringList &keys, const QVariantMap &branches)
{
    cancelUpdates();
    m_followed = branches;
    m_updates.clear();
    m_queue = keys.filter(QRegularExpression(u"^flake:"_s));
    m_queue.removeIf([](const QString &key) { return !Store::validKey(key); });
    m_updatesLeft = int(m_queue.size());
    m_round = new QObject(this);
    emit updated();
    // Three at a time, each one can take a lot of memory.
    for (int i = 0; i < 3; ++i)
        nextUpdate();
}

void Flakes::cancelUpdates()
{
    delete m_round;
    m_round = nullptr;
    m_queue.clear();
    m_updatesLeft = 0;
    emit updated();
}

// The last changes on GitHub, the first one is the newest version.
void Flakes::nextUpdate()
{
    if (m_queue.isEmpty())
        return;
    const QString key = m_queue.takeFirst(); // flake:github:owner/project/commit#package
    const QString forge = key.section(u':', 1, 1);
    const QString address = key.section(u':', 2).section(u'#', 0, 0);
    const QString project = Forge::project(forge + u':' + address.section(u'/', 0, 1));
    const QString current = address.section(u'/', 2).section(u'?', 0, 0);
    const QString folder = address.contains(u'?') ? u'?' + address.section(u'?', 1) : QString();
    const QString attribute = key.section(u'#', 1);
    const QString branch = m_followed[key].toString();

    QNetworkRequest request(Forge::commits(project, branch));
    request.setHeader(QNetworkRequest::UserAgentHeader, u"nihility-center"_s);
    request.setTransferTimeout(20000);
    QNetworkReply *reply = m_network.get(request);
    reply->setParent(m_round);
    connect(reply, &QNetworkReply::finished, m_round, [this, reply, key, project, current, folder, attribute, branch] {
        reply->deleteLater();
        QVariantMap update { { u"old"_s, key }, { u"project"_s, project }, { u"name"_s, project.section(u'/', 1) }, { u"from"_s, current }, { u"branch"_s, branch }, { u"folder"_s, folder } };
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonArray commits = QJsonDocument::fromJson(reply->readAll()).array();
        // GitLab names them "id", "title" and "committed_date".
        const bool gitlab = Forge::name(project) == "gitlab"_L1;
        const auto id = [gitlab](const QJsonValue &commit) { return commit[gitlab ? "id"_L1 : "sha"_L1].toString(); };
        const QString latest = id(commits.first());
        const QString next = u"flake:"_s + Forge::source(project) + u'/' + latest + folder + u'#' + attribute;
        if (reply->error() != QNetworkReply::NoError || !Store::validKey(next)) {
            addUpdate(update, u"failed"_s, code == 403 || code == 429 ? u"github"_s : code == 404 ? u"no-flake"_s : code == 0 ? u"network"_s : u"read"_s);
            return;
        }
        if (latest == current) {
            addUpdate(update, u"same"_s);
            return;
        }
        // shortcut: follows the dates, so an old branch merged late is not counted. Ask GitHub to compare if the number matters.
        QStringList changes;
        bool known = false;
        for (const QJsonValue &commit : commits) {
            known = id(commit) == current;
            if (known)
                break;
            const QString message = gitlab ? commit["title"_L1].toString() : commit["commit"_L1]["message"_L1].toString();
            changes << message.section(u'\n', 0, 0).simplified();
        }
        update[u"key"_s] = next;
        update[u"to"_s] = latest;
        update[u"date"_s] = gitlab ? commits.first()["committed_date"_L1].toString() : commits.first()["commit"_L1]["committer"_L1]["date"_L1].toString();
        update[u"known"_s] = known;
        update[u"count"_s] = changes.size();
        update[u"changes"_s] = changes.mid(0, 3);
        compare(update, attribute);
    });
}

// The function of Nix that reads one application in a flake.
QString Flakes::reading(const QString &attribute)
{
    // A module has no version: the one of the main package is shown, and any change of the project counts.
    const QString kind = attribute.section(u'.', 0, 0);
    const bool module = kind == "nixosModules"_L1 || kind == "homeModules"_L1 || kind == "homeManagerModules"_L1;
    const QString path = module ? u"if f ? "_s + kind + u".\""_s + attribute.section(u'.', 1) + u"\" then f.outPath else \"\""_s : u"p.outPath or \"\""_s;
    return u"(f: let p = f.packages.%1.\"%2\" or { }; in { "
           "name = text (p.pname or (builtins.parseDrvName (p.name or \"\")).name); "
           "version = text (p.version or (builtins.parseDrvName (p.name or \"\")).version); "
           "path = text (%3); })"_s.arg(systemName(), module ? u"default"_s : attribute, path);
}

// Nix reads both versions: a change on GitHub does not always change the application.
void Flakes::compare(QVariantMap update, const QString &attribute)
{
    const QString project = Forge::source(update[u"project"_s].toString()) + u'/';
    const QString folder = update[u"folder"_s].toString();
    const QString question = u"let flake = %1; %3read = %4; in { inherit caches; new = read flake; old = read %2; }"_s
                                 .arg(Forge::opened(project + update[u"to"_s].toString() + folder), Forge::opened(project + update[u"from"_s].toString() + folder), nixHelpers, reading(attribute));
    auto *process = new QProcess(m_round);
    process->setStandardInputFile(QProcess::nullDevice());
    connect(process, &QProcess::finished, m_round, [this, process, update](int code) mutable {
        process->deleteLater();
        const QJsonObject answer = QJsonDocument::fromJson(process->readAllStandardOutput()).object();
        const QJsonValue older = answer["old"_L1];
        const QJsonValue newer = answer["new"_L1];
        if (code != 0) {
            qWarning().noquote() << QString::fromUtf8(process->readAllStandardError()).right(2000);
            addUpdate(update, u"failed"_s, u"read"_s);
            return;
        }
        if (newer["path"_L1].toString().isEmpty()) {
            addUpdate(update, u"failed"_s, u"gone"_s);
            return;
        }
        if (!newer["name"_L1].toString().isEmpty())
            update[u"name"_s] = newer["name"_L1].toString();
        update[u"oldVersion"_s] = older["version"_L1].toString();
        update[u"version"_s] = newer["version"_L1].toString();
        update[u"caches"_s] = answer["caches"_L1].toString().split(u' ', Qt::SkipEmptyParts);
        const bool same = older["path"_L1] == newer["path"_L1];
        // The card says the same thing from now on.
        const QString old = update[u"old"_s].toString();
        m_changed[old + u' ' + update[u"to"_s].toString()] = !same;
        if (same && m_newer.removeAll(old) > 0)
            emit watched();
        addUpdate(update, same ? u"same"_s : u"new"_s);
    });
    connect(process, &QProcess::errorOccurred, m_round, [this, process, update](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            addUpdate(update, u"failed"_s, u"read"_s);
        }
    });
    process->start(u"nix"_s, nixOptions + evalOptions + QStringList { question });
}

void Flakes::addUpdate(QVariantMap update, const QString &state, const QString &problem)
{
    update[u"state"_s] = state;
    update[u"problem"_s] = problem;
    m_updates << update;
    if (--m_updatesLeft > 0) {
        emit updated();
        nextUpdate();
        return;
    }
    m_round->deleteLater();
    m_round = nullptr;
    std::sort(m_updates.begin(), m_updates.end(),
        [](const QVariant &a, const QVariant &b) { return a.toMap()[u"name"_s].toString().compare(b.toMap()[u"name"_s].toString(), Qt::CaseInsensitive) < 0; });
    emit updated();
    emit updatesReady();
}

// ---- Watch ---- //

// What git is asked for one branch, tag or the usual branch.
QStringList Flakes::patterns(const QString &reference)
{
    if (reference.isEmpty())
        return { u"HEAD"_s };
    return { u"refs/heads/"_s + reference, u"refs/tags/"_s + reference, u"refs/tags/"_s + reference + u"^{}"_s };
}

// The last line wins: for an annotated tag, "^{}" is the commit and comes after the tag.
QString Flakes::commitOf(const QString &answer)
{
    const QStringList lines = answer.split(u'\n', Qt::SkipEmptyParts);
    return lines.isEmpty() ? QString() : lines.last().section(u'\t', 0, 0);
}

void Flakes::watch(const QStringList &keys, const QVariantMap &branches)
{
    delete m_watch;
    m_watch = new QObject(this);
    // Several packages of one project are asked once.
    QMap<std::pair<QString, QString>, QStringList> groups;
    for (const QString &key : keys)
        if (key.startsWith("flake:"_L1) && Store::validKey(key))
            groups[{ Forge::project(key.section(u':', 1).section(u'/', 0, 1)), branches[key].toString() }] << key;
    m_watching = int(groups.size());
    auto found = std::make_shared<Watch>();
    const auto done = [this, found] {
        if (--m_watching <= 0)
            confirm(found);
    };
    if (groups.isEmpty()) {
        m_watching = 1;
        done();
        return;
    }
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"GIT_TERMINAL_PROMPT"_s, u"0"_s);
    environment.insert(u"LC_ALL"_s, u"C"_s);
    for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
        const QString project = it.key().first;
        auto *git = new QProcess(m_watch);
        git->setProcessEnvironment(environment);
        git->setStandardInputFile(QProcess::nullDevice());
        connect(git, &QProcess::finished, m_watch, [git, project, keys = it.value(), found, done](int code) {
            git->deleteLater();
            const QString error = QString::fromUtf8(git->readAllStandardError());
            // Deleted or private now. Anything else, like no network, says nothing.
            if (code != 0 && (error.contains("not found"_L1) || error.contains("could not read Username"_L1))) {
                found->gone += keys;
                found->news << u"gone "_s + project;
            } else if (code == 0) {
                const QString latest = commitOf(QString::fromUtf8(git->readAllStandardOutput()));
                // One question to Nix for the packages of the same version.
                QMap<QString, QStringList> versions;
                for (const QString &key : keys)
                    if (!latest.isEmpty() && key.section(u'/', 2).left(40) != latest)
                        versions[key.section(u'#', 0, 0)] << key;
                for (const QStringList &same : std::as_const(versions))
                    found->moved.append({ same, latest });
            }
            done();
        });
        connect(git, &QProcess::errorOccurred, m_watch, [done](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                done();
        });
        git->start(u"git"_s, QStringList { u"ls-remote"_s, Forge::repository(project) } + patterns(it.key().second));
    }
}

// A project moves without a change for the application: Nix compares, one project at a time, once for each version.
void Flakes::confirm(const std::shared_ptr<Watch> &found)
{
    while (!found->moved.isEmpty()) {
        const auto [keys, latest] = found->moved.first();
        QStringList unknown;
        for (const QString &key : keys)
            if (!m_changed.contains(key + u' ' + latest))
                unknown << key;
        if (!unknown.isEmpty()) {
            compareAll(unknown, latest, found);
            return;
        }
        found->moved.removeFirst();
        bool changed = false;
        for (const QString &key : keys)
            if (m_changed[key + u' ' + latest]) {
                found->newer << key;
                changed = true;
            }
        if (changed)
            found->news << Forge::project(keys.first().section(u':', 1).section(u'/', 0, 1)) + u' ' + latest;
    }
    m_newer = found->newer;
    m_gone = found->gone;
    m_news = found->news;
    emit watched();
}

void Flakes::compareAll(const QStringList &keys, const QString &latest, const std::shared_ptr<Watch> &found)
{
    const QString address = keys.first().section(u':', 1).section(u'#', 0, 0);
    const QString folder = address.contains(u'?') ? u'?' + address.section(u'?', 1) : QString();
    QString pairs;
    for (const QString &key : keys)
        pairs += u"(let read = %1; in (read flake).path == (read old).path) "_s.arg(reading(key.section(u'#', 1)));
    const QString question = u"let flake = %1; old = %2; %3in [ %4]"_s
                                 .arg(Forge::opened(address.section(u'/', 0, 1) + u'/' + latest + folder), Forge::opened(address), nixHelpers, pairs);
    auto *process = new QProcess(m_watch);
    process->setStandardInputFile(QProcess::nullDevice());
    const auto finish = [this, process, keys, latest, found](const QJsonArray &same) {
        process->deleteLater();
        // Without an answer the card says that something moved, and its button tells the problem.
        for (int i = 0; i < keys.size(); ++i)
            m_changed[keys[i] + u' ' + latest] = !same[i].toBool();
        confirm(found);
    };
    connect(process, &QProcess::finished, m_watch, [process, finish](int code) {
        finish(code == 0 ? QJsonDocument::fromJson(process->readAllStandardOutput()).array() : QJsonArray());
    });
    connect(process, &QProcess::errorOccurred, m_watch, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish({});
    });
    process->start(u"nix"_s, nixOptions + evalOptions + QStringList { question });
}

// ---- Search ---- //

static const QString shopTopic = u"topic:nix-flake"_s;

void Flakes::search(const QString &text)
{
    ++m_search;
    m_results.clear();
    m_searchProblem.clear();
    const QString words = text.simplified();
    // The most known ones alone hide the projects made for Nix, so both are asked.
    const QStringList questions = words.isEmpty() ? QStringList { shopTopic, u"repo:fufexan/nix-gaming repo:mrshmllow/affinity-nix"_s } : QStringList { words, words + u" flake"_s };
    m_waiting = int(questions.size());
    for (const QString &question : questions) {
        QUrl url(u"https://api.github.com/search/repositories"_s);
        QUrlQuery query;
        query.addQueryItem(u"q"_s, QString::fromLatin1(QUrl::toPercentEncoding(question)));
        query.addQueryItem(u"sort"_s, u"stars"_s);
        query.addQueryItem(u"per_page"_s, words.isEmpty() ? u"60"_s : u"30"_s);
        url.setQuery(query);
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::UserAgentHeader, u"nihility-center"_s);
        request.setTransferTimeout(15000);
        QNetworkReply *reply = m_network.get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply, search = m_search, shop = question == shopTopic] {
            reply->deleteLater();
            if (search == m_search)
                readSearch(reply, shop);
        });
    }
    emit searched();
}

// GitHub cannot search for a file without an account, so the flake.nix of each project is checked.
// "shop": nobody typed a name, so what is only for the people who write Nix stays out.
void Flakes::readSearch(QNetworkReply *reply, bool shop)
{
    const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError)
        m_searchProblem = code == 403 || code == 429 ? u"github-search"_s : u"network"_s;
    // The personal configurations of people are flakes too, but there is nothing to install in them.
    static const QRegularExpression personal(u"dot-?files?|\\bdots\\b|nix(os)?-?(config|dots)|homelab"_s, QRegularExpression::CaseInsensitiveOption);
    for (const QJsonValue &item : QJsonDocument::fromJson(reply->readAll())["items"_L1].toArray()) {
        const QString project = item["full_name"_L1].toString();
        if (address(project).isEmpty() || personal.match(project).hasMatch())
            continue;
        static const QRegularExpression craft(u"\\b(config(uration)?s?|dots|rice|book|guide|learn|tutorials?|templates?|librar(y|ies)|functions|modules?|framework|devshells?|deploy(ment)?|nixos|flakes|files|darwin|derivations|expression|homebrew|nix package manager)\\b"_s, QRegularExpression::CaseInsensitiveOption);
        if (shop && craft.match(project.section(u'/', 1) + u' ' + item["description"_L1].toString()).hasMatch())
            continue;
        // ":heart:" is a drawing on GitHub only.
        static const QRegularExpression drawing(u":[a-z][a-z0-9_+-]*:"_s);
        const QVariantMap result { { u"project"_s, project }, { u"description"_s, item["description"_L1].toString().remove(drawing).simplified() }, { u"stars"_s, item["stargazers_count"_L1].toInt() } };
        QNetworkRequest request(QUrl(u"https://raw.githubusercontent.com/"_s + project + u"/HEAD/flake.nix"_s));
        request.setTransferTimeout(8000);
        QNetworkReply *check = m_network.head(request);
        ++m_waiting;
        connect(check, &QNetworkReply::finished, this, [this, check, result, search = m_search] {
            check->deleteLater();
            if (search != m_search)
                return;
            if (check->error() == QNetworkReply::NoError && !m_results.contains(result))
                m_results << result;
            finishSearch();
        });
    }
    finishSearch();
}

void Flakes::finishSearch()
{
    if (--m_waiting > 0)
        return;
    std::stable_sort(m_results.begin(), m_results.end(),
        [](const QVariant &a, const QVariant &b) { return a.toMap()[u"stars"_s].toInt() > b.toMap()[u"stars"_s].toInt(); });
    if (!m_results.isEmpty())
        m_searchProblem.clear();
    emit searched();
}
