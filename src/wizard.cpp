#include "wizard.h"

#include "catalog.h"
#include "flakefile.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>

#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

QString read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

bool looksLikeNixos(const QString &folder)
{
    const QString text = read(folder + u"/flake.nix"_s);
    return FlakeFile::mentions(text, u"nixosConfigurations"_s) || FlakeFile::mentions(text, u"nixosSystem"_s);
}

} // namespace

Wizard::Wizard(Store *store, bool needed, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_needed(needed)
{
    if (const passwd *entry = ::getpwuid(::getuid()))
        m_user = QString::fromLocal8Bit(entry->pw_name);
}

// Where Nihility Center is downloaded from. Written once in flake.nix, empty while it is not online.
QString Wizard::address()
{
    return qEnvironmentVariable("NIHILITY_CENTER_URL", QStringLiteral(NIHILITY_CENTER_ADDRESS));
}

void Wizard::stop(const QString &problem, const QString &message)
{
    m_busy = false;
    m_problem = problem;
    m_message = message;
    m_changes.clear();
    emit changed();
}

// ---- Folder ---- //

// Looks in the usual places, one folder deep: ~/nixos, ~/.config/nixos, ~/.dotfiles/nixos, /etc/nixos...
void Wizard::scan()
{
    if (::getuid() == 0) {
        stop(u"root"_s);
        return;
    }
    QStringList places;
    for (const char *name : { "NH_OS_FLAKE", "NH_FLAKE", "FLAKE" })
        if (const QString path = qEnvironmentVariable(name).section(u'#', 0, 0); path.startsWith(u'/'))
            places << path;
    const QString home = QDir::homePath();
    for (const QString &root : { home, home + u"/.config"_s, home + u"/Documents"_s, home + u"/dotfiles"_s, home + u"/.dotfiles"_s }) {
        places << root;
        for (const QString &name : QDir(root).entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name))
            if (name != ".cache"_L1 && name != ".local"_L1 && name != ".git"_L1)
                places << root + u'/' + name;
    }
    const QString system = qEnvironmentVariable("NIHILITY_CENTER_ETC", u"/etc/nixos"_s);
    places << system;

    m_folders.clear();
    QStringList known;
    for (const QString &place : std::as_const(places)) {
        const QString path = QFileInfo(place).canonicalFilePath();
        if (path.isEmpty() || known.contains(path) || !looksLikeNixos(path))
            continue;
        known << path;
        m_folders << path;
    }
    if (!known.isEmpty()) {
        choose(known.first());
        return;
    }
    m_folder.clear();
    m_hosts.clear();
    m_host.clear();
    stop(QFile::exists(system + u"/configuration.nix"_s) ? u"no-flake"_s : u"no-config"_s);
}

void Wizard::choose(const QString &folder)
{
    const QUrl url(folder);
    const QString path = QFileInfo(url.isLocalFile() ? url.toLocalFile() : folder).canonicalFilePath();
    if (path.isEmpty())
        return;
    if (!m_folders.contains(path))
        m_folders << path;
    m_folder = path;
    m_hosts.clear();
    m_host.clear();
    ++m_question;

    const QFileInfo flake(path + u"/flake.nix"_s);
    if (!flake.exists())
        stop(u"no-flake"_s);
    else if (!flake.isWritable() || !QFileInfo(path).isWritable())
        stop(u"read-only"_s);
    else
        readHosts();
}

// ---- Computer ---- //

// Asks Nix for the names in nixosConfigurations: it is right even when they come from other files.
void Wizard::readHosts()
{
    stop({});
    m_busy = true;
    emit changed();
    auto *process = new QProcess(this);
    const int question = m_question;
    connect(process, &QProcess::finished, this, [this, process, question](int code) {
        const QJsonArray names = QJsonDocument::fromJson(process->readAllStandardOutput()).array();
        const QString error = QString::fromUtf8(process->readAllStandardError()).trimmed();
        process->deleteLater();
        if (question != m_question)
            return;
        if (code != 0) {
            stop(u"unreadable"_s, error.last(std::min<qsizetype>(error.size(), 1500)));
            return;
        }
        for (const QJsonValue &name : names)
            m_hosts << name.toString();
        const QString computer = QSysInfo::machineHostName();
        if (m_hosts.isEmpty())
            stop(u"no-host"_s);
        else if (m_hosts.contains(computer) || m_hosts.size() == 1)
            chooseHost(m_hosts.contains(computer) ? computer : m_hosts.first());
        else
            stop({});
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, question](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        if (question == m_question)
            stop(u"unreadable"_s, u"nix"_s);
    });
    process->start(u"nix"_s,
        { u"--extra-experimental-features"_s, u"nix-command flakes"_s, u"eval"_s, u"--json"_s, u"--no-write-lock-file"_s,
            m_folder + u"#nixosConfigurations"_s, u"--apply"_s, u"builtins.attrNames"_s });
}

void Wizard::chooseHost(const QString &host)
{
    if (!m_hosts.contains(host))
        return;
    m_host = host;
    prepare();
}

// ---- Lines ---- //

QString Wizard::moduleFile(const QString &user, const QString &folder, const QString &host)
{
    return u"{ ... }:\n\n{\n"
           "  # Written by Nihility Center. The applications are in nihility-center.json.\n"
           "  programs.nihility-center = {\n"
           "    enable = true;\n"
           "    user = %1;\n"
           "    flake = %2;\n"
           "    host = %3;\n"
           "    list = ./nihility-center.json;\n"
           "  };\n"
           "}\n"_s.arg(FlakeFile::quoted(user), FlakeFile::quoted(folder), FlakeFile::quoted(host));
}

void Wizard::prepare()
{
    m_busy = false;
    m_problem.clear();
    m_message.clear();
    m_changes.clear();
    const QString path = m_folder + u"/flake.nix"_s;
    const QString before = read(path);
    m_nixpkgs = readChannel(m_folder).input;
    if (m_nixpkgs.isEmpty() && FlakeFile::mentions(before, u"nixpkgs"_s))
        m_nixpkgs = u"nixpkgs"_s;

    // The lines are already there, written by hand or by a previous try.
    const bool present = FlakeFile::mentions(before, u"nihility-center"_s);
    if (!present && address().isEmpty()) {
        stop(u"no-address"_s);
        return;
    }
    if (!present) {
        const FlakeFile::Answer answer = FlakeFile::addStore(before, { m_host, m_hosts.size() == 1, address(), m_nixpkgs });
        if (!answer.problem.isEmpty()) {
            stop(u"manual"_s, answer.problem);
            return;
        }
        m_changes.append({ u"flake.nix"_s, false, before.toUtf8(), answer.text.toUtf8() });
    }
    const QString module = m_folder + u"/nihility-center.nix"_s;
    if (!present || (!QFile::exists(module) && before.contains("./nihility-center.nix"_L1)))
        m_changes.append({ u"nihility-center.nix"_s, !QFile::exists(module), read(module).toUtf8(), moduleFile(m_user, m_folder, m_host).toUtf8() });
    emit changed();
}

QString Wizard::manualInput() const
{
    return u"inputs."_s + FlakeFile::inputLines({ m_host, true, address(), m_nixpkgs }, {}).trimmed();
}

QString Wizard::manualModules() const
{
    return u"inputs.nihility-center.nixosModules.default\n(inputs.nihility-center.lib.fromList ./nihility-center.json)\n./nihility-center.nix"_s;
}

// For a folder that belongs to root, like /etc/nixos. Never over a folder that exists.
QString Wizard::moveCommands() const
{
    QString target = QDir::homePath() + u"/nixos"_s;
    for (int i = 2; QFileInfo::exists(target); ++i)
        target = QDir::homePath() + u"/nixos-"_s + QString::number(i);
    const auto shell = [](QString path) { return u'\'' + path.replace(u'\'', "'\\''"_L1) + u'\''; };
    return u"sudo cp -r "_s + shell(m_folder) + u' ' + shell(target) + u"\nsudo chown -R "_s + m_user + u": "_s + shell(target);
}

// The lines that change, with two lines around them. "kind" is "add", "remove", "same" or "skip".
QVariantList Wizard::difference(const QString &before, const QString &after)
{
    const QStringList a = before.isEmpty() ? QStringList() : before.split(u'\n');
    const QStringList b = after.split(u'\n');
    const qsizetype width = b.size() + 1;
    QList<int> common((a.size() + 1) * width, 0);
    for (qsizetype i = a.size() - 1; i >= 0; --i)
        for (qsizetype j = b.size() - 1; j >= 0; --j)
            common[i * width + j] = a[i] == b[j] ? common[(i + 1) * width + j + 1] + 1
                                                 : std::max(common[(i + 1) * width + j], common[i * width + j + 1]);
    QList<std::pair<QString, QString>> rows;
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < a.size() || j < b.size()) {
        if (i < a.size() && j < b.size() && a[i] == b[j]) {
            rows.append({ u"same"_s, a[i] });
            ++i;
            ++j;
        } else if (i < a.size() && (j == b.size() || common[(i + 1) * width + j] >= common[i * width + j + 1])) {
            rows.append({ u"remove"_s, a[i++] });
        } else {
            rows.append({ u"add"_s, b[j++] });
        }
    }
    if (!rows.isEmpty() && rows.last().second.isEmpty())
        rows.removeLast();

    QVariantList result;
    bool skipped = false;
    for (qsizetype row = 0; row < rows.size(); ++row) {
        bool near = false;
        for (qsizetype other = std::max<qsizetype>(0, row - 2); other <= std::min(rows.size() - 1, row + 2); ++other)
            near = near || rows[other].first != "same"_L1;
        if (near)
            result << QVariantMap { { u"kind"_s, rows[row].first }, { u"text"_s, rows[row].second } };
        else if (!skipped)
            result << QVariantMap { { u"kind"_s, u"skip"_s }, { u"text"_s, u"..."_s } };
        skipped = !near;
    }
    return result;
}

QVariantList Wizard::preview() const
{
    QVariantList list;
    for (const Change &change : m_changes)
        list << QVariantMap { { u"name"_s, change.name }, { u"created"_s, change.created },
            { u"rows"_s, difference(QString::fromUtf8(change.before), QString::fromUtf8(change.after)) } };
    return list;
}

// ---- Install ---- //

void Wizard::install()
{
    if (m_busy || !m_problem.isEmpty() || m_host.isEmpty())
        return;
    // Someone may have edited the files since the preview: then it is shown again.
    for (const Change &change : std::as_const(m_changes))
        if (read(m_folder + u'/' + change.name).toUtf8() != change.before) {
            prepare();
            return;
        }
    QList<std::pair<QString, QByteArray>> files;
    for (const Change &change : std::as_const(m_changes))
        files.append({ m_folder + u'/' + change.name, change.after });
    m_store->install({ m_folder, m_host, m_folder + u"/nihility-center.json"_s, {}, {} }, files);
}

void Wizard::copy(const QString &text) const
{
    QGuiApplication::clipboard()->setText(text);
}
