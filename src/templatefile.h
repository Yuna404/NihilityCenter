#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

// The color templates, in the format of github.com/noctalia-dev/community-templates: a folder for each application, with a
// template.toml. They are put in place as they are for Noctalia, and rewritten for matugen, that DankMaterialShell uses.
namespace TemplateFile {

struct Entry {
    QString name;
    QString input;
    QString dark; // instead of "input"
    QString light;
    QStringList outputs;
    QString place; // a command that prints the other outputs
    QString before;
    QString after;
    QString undo;
    QString needs; // a path that must exist
    QString action; // what only Noctalia can do
    int index = 0;
};

struct App {
    QString id;
    QString name;
    QString category;
    QString folder;
    QList<Entry> entries;
    bool valid() const { return !id.isEmpty() && !entries.isEmpty(); }
    // The commands that it runs, without the ones that only take it away.
    QStringList commands() const;
};

App read(const QString &folder);
// "~" and "$XDG_CONFIG_HOME" become real folders. Another path starts in "folder".
QString resolve(const QString &path, const QString &folder);
// The folder that tells if the owner of this file is there, when a template is made for several programs.
QString clientFolder(const QString &output);
// The same template for matugen. "unknown" gets what it cannot do.
QString forMatugen(const QString &text, const QString &folder, QStringList *unknown);

// Everything that "target" must contain, by path. The file of the shell has the key "".
QMap<QString, QByteArray> build(const App &app, const QString &key, const QString &target, bool matugen, QStringList *unknown);

// What a shell already writes with its own templates.
QStringList outputs(const QString &toml, const QString &folder);

}
