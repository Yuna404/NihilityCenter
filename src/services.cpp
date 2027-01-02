#include "services.h"
#include "desktop.h"
#include "trial.h"

#include <QDesktopServices>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <grp.h>
#include <memory>
#include <unistd.h>
#include <vector>

using namespace Qt::StringLiterals;

namespace {

QJsonArray catalogue()
{
    QFile file(u":/qt/qml/NihilityCenter/data/services.json"_s);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).array() : QJsonArray();
}

QString me()
{
    return qEnvironmentVariable("USER");
}

// Added to a group since this session was opened: the programs do not know it yet.
bool waitsForSession(const QString &name)
{
    const struct group *group = name.isEmpty() ? nullptr : ::getgrnam(name.toUtf8().constData());
    if (!group)
        return false;
    bool member = false;
    for (char **one = group->gr_mem; *one; ++one)
        member = member || me() == QString::fromUtf8(*one);
    std::vector<gid_t> groups(size_t(std::max(0, ::getgroups(0, nullptr))));
    if (::getgroups(int(groups.size()), groups.data()) < 0)
        return false;
    return member && std::find(groups.begin(), groups.end(), group->gr_gid) == groups.end();
}

} // namespace

Services::Services(const QStringList &missing, const QString &sessions, QObject *parent)
    : QObject(parent)
    , m_sessions(sessions)
{
    for (const QJsonValue &value : catalogue()) {
        const QString id = value["id"_L1].toString();
        if (missing.contains(id))
            continue;
        QVariantMap item = value.toObject().toVariantMap();
        item[u"key"_s] = u"service:"_s + id;
        item[u"runs"_s] = !value["units"_L1].toArray().isEmpty();
        m_items << item;
    }
    readSessions();
}

bool Services::known(const QString &id)
{
    const QJsonArray all = catalogue();
    return std::any_of(all.begin(), all.end(), [&](const QJsonValue &item) { return item["id"_L1].toString() == id; });
}

bool Services::login(const QString &id)
{
    const QJsonArray all = catalogue();
    return std::any_of(all.begin(), all.end(), [&](const QJsonValue &item) { return item["id"_L1].toString() == id && item["group"_L1].toString() == "login"_L1; });
}

QVariantMap Services::find(const QString &id) const
{
    for (const QVariant &item : m_items)
        if (item.toMap()[u"id"_s].toString() == id)
            return item.toMap();
    return {};
}

QString Services::behind(const QString &attribute) const
{
    for (const QVariant &item : m_items)
        if (item.toMap()[u"packages"_s].toStringList().contains(attribute))
            return item.toMap()[u"id"_s].toString();
    return {};
}

// ---- Desktops ---- //

void Services::readSessions()
{
    QFile file(m_sessions);
    if (!file.open(QIODevice::ReadOnly))
        return;
    QStringList known;
    for (const QVariant &item : std::as_const(m_items))
        known << item.toMap()[u"sessions"_s].toStringList();
    QString login;
    QStringList others;
    for (const QString &line : QString::fromUtf8(file.readAll()).split(u'\n')) {
        const QString name = line.section(u' ', 1);
        if (line.startsWith("login "_L1))
            login = name;
        else if (line.startsWith("desktop "_L1) && !known.contains(name))
            others << name;
    }
    if (login == m_login && others == m_others)
        return;
    m_login = login;
    m_others = others;
    emit changed();
}

QString Services::desktop() const
{
    // "Hyprland", "ubuntu:GNOME"
    const QStringList names = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower().split(u':');
    for (const QVariant &value : m_items) {
        const QVariantMap item = value.toMap();
        if (item.contains(u"sessions"_s) && (names.contains(item[u"id"_s].toString()) || names.contains(item[u"desktop"_s].toString())))
            return item[u"id"_s].toString();
    }
    return {};
}

// ---- What runs now ---- //

void Services::set(const QString &id, const QString &name, const QVariant &value)
{
    QVariantMap state = m_states[id].toMap();
    if (state.contains(name) && state[name] == value)
        return;
    state[name] = value;
    m_states[id] = state;
    emit changed();
}

void Services::refresh()
{
    for (const QVariant &value : std::as_const(m_items)) {
        const QVariantMap item = value.toMap();
        const QString id = item[u"id"_s].toString();
        const QString file = item[u"open"_s].toString();
        set(id, u"openable"_s, !file.isEmpty() && !QStandardPaths::locate(QStandardPaths::ApplicationsLocation, file).isEmpty());
        set(id, u"session"_s, waitsForSession(item[u"member"_s].toString()));
    }
    readSessions();
    ask(false);
    ask(true);
}

void Services::ask(bool user)
{
    QStringList ids;
    QStringList units;
    for (const QVariant &value : std::as_const(m_items)) {
        const QVariantMap item = value.toMap();
        if (item[u"runs"_s].toBool() && item[u"user"_s].toBool() == user) {
            ids << item[u"id"_s].toString();
            units << item[u"units"_s].toStringList().first();
        }
    }
    if (units.isEmpty())
        return;
    auto *process = new QProcess(this);
    connect(process, &QProcess::errorOccurred, process, &QObject::deleteLater);
    connect(process, &QProcess::finished, this, [this, process, ids] {
        // One block for each unit, in the same order.
        const QStringList blocks = QString::fromUtf8(process->readAllStandardOutput()).trimmed().split(u"\n\n"_s);
        process->deleteLater();
        if (blocks.size() != ids.size())
            return;
        for (qsizetype i = 0; i < ids.size(); ++i) {
            const bool active = blocks[i].contains("ActiveState=active"_L1);
            set(ids[i], u"active"_s, active);
            if (ids[i] == "tailscale"_L1) {
                if (active)
                    askTailscale();
                else
                    set(ids[i], u"connected"_s, false);
            }
        }
    });
    process->start(u"systemctl"_s, (user ? QStringList { u"--user"_s } : QStringList()) + QStringList { u"show"_s, u"--no-pager"_s, u"-p"_s, u"Id,ActiveState"_s, u"--"_s } + units);
}

void Services::askTailscale()
{
    auto *process = new QProcess(this);
    connect(process, &QProcess::errorOccurred, process, &QObject::deleteLater);
    connect(process, &QProcess::finished, this, [this, process] {
        const QString state = QJsonDocument::fromJson(process->readAllStandardOutput())["BackendState"_L1].toString();
        process->deleteLater();
        set(u"tailscale"_s, u"connected"_s, state == "Running"_L1);
    });
    process->start(u"tailscale"_s, { u"status"_s, u"--json"_s, u"--peers=false"_s });
}

// ---- Actions ---- //

void Services::start(const QString &program, const QStringList &arguments, const std::function<void(int, const QString &)> &done)
{
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    // The answers are compared, so they must be in English.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"LC_ALL"_s, u"C"_s);
    m_process->setProcessEnvironment(environment);
    m_process->setStandardInputFile(QProcess::nullDevice());
    auto output = std::make_shared<QString>();
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this, output] {
        *output += QString::fromUtf8(m_process->readAllStandardOutput());
        static const QRegularExpression page(u"https://login\\.tailscale\\.com/[A-Za-z0-9/_-]+(?=\\s)"_s);
        if (const auto match = page.match(*output); m_address.isEmpty() && match.hasMatch()) {
            m_address = match.captured();
            emit changed();
            QDesktopServices::openUrl(QUrl(m_address));
        }
    });
    connect(m_process, &QProcess::finished, this, [this, output, done](int code, QProcess::ExitStatus status) {
        m_process->deleteLater();
        m_process = nullptr;
        done(status == QProcess::NormalExit ? code : -1, *output);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_process->deleteLater();
        m_process = nullptr;
        done(-1, {});
    });
    m_process->start(program, arguments);
}

void Services::finish(const QString &problem)
{
    m_failed = problem.isEmpty() ? QString() : m_working;
    m_problem = problem;
    m_working.clear();
    m_address.clear();
    emit changed();
    refresh();
}

// systemctl asks for the password with the window of the desktop.
void Services::run(const QString &id, bool on)
{
    const QVariantMap item = find(id);
    if (!m_working.isEmpty() || !item[u"runs"_s].toBool())
        return;
    m_working = id;
    m_failed.clear();
    emit changed();
    const QStringList units = item[u"units"_s].toStringList();
    QStringList arguments { on ? u"start"_s : u"stop"_s, u"--"_s };
    // A socket would start its service again.
    arguments += on ? QStringList { units.first() } : units;
    if (item[u"user"_s].toBool())
        arguments.prepend(u"--user"_s);
    start(u"systemctl"_s, arguments, [this](int code, const QString &output) {
        finish(code == 0 ? QString()
                : output.contains("Access denied"_L1) || output.contains("authentication required"_L1) || output.contains("not authorized"_L1, Qt::CaseInsensitive) ? u"svPassword"_s
                                                                                                                                                                    : u"svFailed"_s);
    });
}

void Services::open(const QString &id)
{
    const QVariantMap item = find(id);
    const QString file = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, item[u"open"_s].toString());
    if (!item[u"open"_s].toString().isEmpty() && !launchLine(Trial::line(file))) {
        m_failed = id;
        m_problem = u"svNoWindow"_s;
        emit changed();
    }
}

void Services::connectTailscale()
{
    if (!m_working.isEmpty())
        return;
    m_working = u"tailscale"_s;
    m_failed.clear();
    emit changed();
    login(false);
}

// "tailscale up" waits until the user accepted this computer on the web page.
void Services::login(bool allowed)
{
    start(u"tailscale"_s, { u"up"_s }, [this, allowed](int code, const QString &output) {
        if (code == 0) {
            finish({});
        } else if (!allowed && output.contains("access denied"_L1, Qt::CaseInsensitive)) {
            // Tailscale was turned on elsewhere, without giving it to this user.
            start(u"pkexec"_s, { u"tailscale"_s, u"set"_s, u"--operator="_s + me() }, [this](int code, const QString &) {
                if (code == 0)
                    login(true);
                else
                    finish(u"svPassword"_s);
            });
        } else {
            finish(u"svFailed"_s);
        }
    });
}

void Services::cancel()
{
    if (!m_process)
        return;
    stop();
    finish({});
}

void Services::stop()
{
    if (!m_process)
        return;
    QProcess *process = m_process;
    m_process = nullptr;
    process->disconnect(this);
    connect(process, &QProcess::finished, process, &QObject::deleteLater);
    process->terminate();
}
