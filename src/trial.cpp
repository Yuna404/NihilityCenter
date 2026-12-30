#include "trial.h"
#include "desktop.h"
#include "store.h"

#include <QDir>
#include <QStandardPaths>

#include <csignal>
#include <unistd.h>

using namespace Qt::StringLiterals;

void Trial::start(const QString &flake, const QString &nixpkgsInput, const QString &attribute)
{
    if (busy() || flake.isEmpty() || nixpkgsInput.isEmpty() || !Store::validKey(u"nix:"_s + attribute))
        return;
    m_attribute = attribute;
    m_process = new QProcess(this);
    // Its own group, so that a cancel also stops what nix started.
    m_process->setChildProcessModifier([] { ::setpgid(0, 0); });
    m_process->setStandardInputFile(QProcess::nullDevice());
    m_process->setStandardErrorFile(QProcess::nullDevice());
    connect(m_process, &QProcess::finished, this, [this, process = m_process.data()](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        if (process != m_process)
            return;
        m_process = nullptr;
        const QStringList packages = QString::fromUtf8(process->readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts);
        if (status != QProcess::NormalExit || code != 0 || packages.isEmpty()) {
            setState(u"failed"_s);
            return;
        }
        const QStringList line = command(packages);
        if (line.isEmpty()) {
            setState(u"terminal"_s);
            return;
        }
        setState(launch(line) ? u"opened"_s : u"failed"_s);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, process = m_process.data()](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || process != m_process)
            return;
        process->deleteLater();
        m_process = nullptr;
        setState(u"failed"_s);
    });
    // Without this, a proprietary application cannot be tried.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"NIXPKGS_ALLOW_UNFREE"_s, u"1"_s);
    m_process->setProcessEnvironment(environment);
    setState(u"getting"_s);
    m_process->start(u"nix"_s,
        { u"--extra-experimental-features"_s, u"nix-command flakes"_s, u"build"_s, u"--impure"_s, u"--no-link"_s, u"--print-out-paths"_s,
            u"--inputs-from"_s, flake, nixpkgsInput + u'#' + attribute });
}

QStringList Trial::command(const QStringList &packages)
{
    QStringList best;
    for (const QString &package : packages) {
        const QDir folder(package + u"/share/applications"_s);
        for (const QString &name : folder.entryList({ u"*.desktop"_s }, QDir::Files, QDir::Name)) {
            const QMap<QString, QString> desktop = readDesktop(folder.filePath(name));
            if (desktop.value(u"NoDisplay"_s) == "true"_L1 || desktop.value(u"Terminal"_s) == "true"_L1)
                continue;
            const QStringList line = Trial::line(folder.filePath(name), package + u"/bin"_s);
            // An office suite has one file for each part: the main one has the shortest command.
            if (!line.isEmpty() && (best.isEmpty() || line.size() < best.size()))
                best = line;
        }
    }
    return best;
}

// Empty when its program cannot be found.
QStringList Trial::line(const QString &file, const QString &programs)
{
    QStringList line = QProcess::splitCommand(readDesktop(file).value(u"Exec"_s));
    // "%U" is for files to open, there are none.
    line.removeIf([](const QString &part) { return part.size() == 2 && part[0] == u'%' && part[1] != u'%'; });
    if (line.isEmpty())
        return {};
    line.replaceInStrings(u"%%"_s, u"%"_s);
    if (!line.first().startsWith(u'/')) {
        const QString inside = programs.isEmpty() ? QString() : QStandardPaths::findExecutable(line.first(), { programs });
        line.first() = inside.isEmpty() ? QStandardPaths::findExecutable(line.first()) : inside;
    }
    return line.first().isEmpty() ? QStringList() : line;
}

bool Trial::launch(QStringList line)
{
    if (line.isEmpty())
        return false;
    QProcess application;
    // The libraries of Nihility Center are not the ones of the application.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const QString &name : { u"QT_PLUGIN_PATH"_s, u"QML2_IMPORT_PATH"_s, u"NIXPKGS_QT6_QML_IMPORT_PATH"_s, u"QSG_USE_SIMPLE_ANIMATION_DRIVER"_s })
        environment.remove(name);
    application.setProcessEnvironment(environment);
    application.setProgram(line.takeFirst());
    application.setArguments(line);
    application.setWorkingDirectory(QDir::homePath());
    application.setStandardInputFile(QProcess::nullDevice());
    application.setStandardOutputFile(QProcess::nullDevice());
    application.setStandardErrorFile(QProcess::nullDevice());
    return application.startDetached();
}

void Trial::cancel()
{
    stop();
    setState(u"idle"_s);
}

void Trial::stop()
{
    if (!m_process)
        return;
    QProcess *process = m_process;
    m_process = nullptr;
    process->disconnect(this);
    connect(process, &QProcess::finished, process, &QObject::deleteLater);
    if (process->processId() > 0)
        ::kill(-process->processId(), SIGTERM);
}

void Trial::setState(const QString &state)
{
    m_state = state;
    emit changed();
}
