#pragma once

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMap>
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
