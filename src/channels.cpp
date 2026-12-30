#include "channels.h"

#include <QDateTime>
#include <QDir>
#include <QHash>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

using namespace Qt::StringLiterals;

Channels::Channels(const QString &flake, QObject *parent)
    : QObject(parent)
    , m_flake(flake)
    , m_settings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/nihility-center/settings.ini"_s)
    , m_state(QStandardPaths::writableLocation(QStandardPaths::StateLocation) + u"/channels.ini"_s)
{
    m_choice = QSettings(m_settings, QSettings::IniFormat).value("channel").toString() == "unstable"_L1 ? u"unstable"_s : u"stable"_s;
    const QSettings known(m_state, QSettings::IniFormat);
    m_stable = { known.value("stable").toString(), known.value("stableCommit").toString() };
    m_unstable = { u"nixos-unstable"_s, known.value("unstableCommit").toString() };
}

// Which of the two the configuration follows, whatever its variant (-small...).
QString Channels::own() const
{
    const QString name = configuration();
    if (name.contains("unstable"_L1))
        return u"unstable"_s;
    return m_stable.valid() && name.contains(number()) ? u"stable"_s : QString();
}

QString Channels::source() const
{
    return from(m_choice);
}

QString Channels::active() const
{
    const QString used = source();
    return used.isEmpty() ? own() : used;
}

QStringList Channels::available() const
{
    QStringList list;
    for (const QString &channel : { u"stable"_s, u"unstable"_s })
        if (pin(channel).valid() || own() == channel)
            list << channel;
    return list;
}

Channel Channels::current() const
{
    Channel channel = readChannel(m_flake);
    if (const Pin wanted = pin(source()); wanted.valid()) {
        channel.input = u"github:NixOS/nixpkgs/"_s + wanted.commit;
        channel.name = wanted.name;
        channel.hash = wanted.commit;
    }
    return channel;
}

void Channels::choose(const QString &channel)
{
    if (channel == m_choice || !available().contains(channel))
        return;
    m_choice = channel;
    QSettings(m_settings, QSettings::IniFormat).setValue("channel", channel);
    emit changed();
}

void Channels::check()
{
    const QDateTime last = QSettings(m_state, QSettings::IniFormat).value("checked").toDateTime();
    const qint64 age = last.secsTo(QDateTime::currentDateTime());
    if (m_git || m_flake.isEmpty() || (m_stable.valid() && m_unstable.valid() && last.isValid() && age >= 0 && age < 7 * 86400))
        return;
    m_git = new QProcess(this);
    connect(m_git, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (status == QProcess::NormalExit && code == 0)
            read(QString::fromUtf8(m_git->readAllStandardOutput()));
        end();
    });
    connect(m_git, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end();
    });
    // A network that never answers must not hold the window.
    QTimer::singleShot(10000, m_git, &QProcess::kill);
    m_git->start(u"git"_s, { u"ls-remote"_s, u"--heads"_s, u"--tags"_s, u"https://github.com/NixOS/nixpkgs"_s,
        u"refs/heads/nixos-*"_s, u"refs/tags/[0-9][0-9].[0-9][0-9]"_s });
}

// The branch of a new NixOS exists weeks before it is ready. Its tag, "27.05", only comes the day it is out.
void Channels::read(const QString &answer)
{
    static const QRegularExpression line(u"^([0-9a-f]{40})\\trefs/(?:heads/nixos-|tags/)([0-9]{2}\\.[0-9]{2}|unstable)$"_s, QRegularExpression::MultilineOption);
    QHash<QString, QString> branches;
    QString newest;
    for (const QRegularExpressionMatch &match : line.globalMatch(answer)) {
        if (match.captured().contains("refs/heads/"_L1))
            branches[match.captured(2)] = match.captured(1);
        else if (match.captured(2) > newest)
            newest = match.captured(2);
    }
    if (!branches.contains(newest) || !branches.contains(u"unstable"_s))
        return;
    m_stable = { u"nixos-"_s + newest, branches[newest] };
    m_unstable.commit = branches[u"unstable"_s];
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::StateLocation));
    QSettings known(m_state, QSettings::IniFormat);
    known.setValue("stable", m_stable.name);
    known.setValue("stableCommit", m_stable.commit);
    known.setValue("unstableCommit", m_unstable.commit);
    known.setValue("checked", QDateTime::currentDateTime());
}

void Channels::end()
{
    m_git->deleteLater();
    m_git = nullptr;
    emit changed();
}
