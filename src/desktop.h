#pragma once

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QString>
#include <QStringList>

// Every mounted place and its device. QStorageInfo::mountedVolumes asks each of them for its size:
// with a network folder whose server is off, it never comes back.
inline QList<std::pair<QString, QString>> mounts()
{
    QList<std::pair<QString, QString>> found; // place, device
    QFile file(QStringLiteral("/proc/self/mounts"));
    if (!file.open(QIODevice::ReadOnly))
        return found;
    const auto plain = [](const QByteArray &word) {
        QByteArray text;
        for (qsizetype i = 0; i < word.size(); ++i) {
            bool octal = false;
            const char letter = char(word[i] == '\\' ? word.mid(i + 1, 3).toInt(&octal, 8) : 0);
            text += octal ? letter : word[i];
            i += octal ? 3 : 0;
        }
        return QFile::decodeName(text);
    };
    for (const QByteArray &line : file.readAll().split('\n'))
        if (const QList<QByteArray> words = line.split(' '); words.size() > 2)
            found.emplaceBack(plain(words[1]), plain(words[0]));
    return found;
}

// The main part of a .desktop file, without the actions.
inline QMap<QString, QString> readDesktop(const QString &path)
{
    using namespace Qt::StringLiterals;
    QMap<QString, QString> values;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return values;
    bool main = false;
    for (const QString &line : QString::fromUtf8(file.read(1 << 20)).split(u'\n')) {
        const QString text = line.trimmed();
        if (text.startsWith(u'['))
            main = text == "[Desktop Entry]"_L1;
        else if (main && !text.startsWith(u'#') && text.contains(u'='))
            values.insert(text.section(u'=', 0, 0).trimmed(), text.section(u'=', 1).trimmed());
    }
    return values;
}

// Some archives contain folders that cannot be written, so they could not be deleted.
inline bool removeFolder(const QString &path)
{
    if (!QFileInfo::exists(path))
        return true;
    const auto owner = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
    QFile::setPermissions(path, owner);
    QDirIterator folders(path, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (folders.hasNext())
        QFile::setPermissions(folders.next(), owner);
    return QDir(path).removeRecursively();
}

// On its own: closing Nihility Center does not close it.
inline bool launchLine(QStringList line)
{
    using namespace Qt::StringLiterals;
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

// False only when the program of this command is surely not on the computer.
inline bool canRun(const QString &command)
{
    using namespace Qt::StringLiterals;
    // A script, or a word of the shell: only the shell knows.
    static const QRegularExpression script(u"[;|&$`'\"(~\\\\\n]"_s);
    static const QStringList shell { u"cd"_s, u"exec"_s, u"export"_s, u"if"_s, u"for"_s, u"while"_s, u"until"_s, u"source"_s, u"."_s, u"eval"_s, u"["_s, u"[["_s, u"{"_s, u"!"_s, u"command"_s, u"time"_s };
    if (script.match(command).hasMatch())
        return true;
    for (const QString &word : command.simplified().split(u' ', Qt::SkipEmptyParts))
        if (word != "env"_L1 && !word.contains(u'='))
            return word.startsWith(u'-') || shell.contains(word) || !QStandardPaths::findExecutable(word).isEmpty();
    return true;
}
