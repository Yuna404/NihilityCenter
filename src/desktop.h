#pragma once

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QProcess>
#include <QString>
#include <QStringList>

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
