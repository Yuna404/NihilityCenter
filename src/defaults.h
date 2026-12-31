#pragma once

#include <QHash>
#include <QMimeDatabase>
#include <QObject>
#include <QStringList>
#include <QVariant>

// The application that opens each type of file, as every program reads it: the mimeapps.list files.
// https://specifications.freedesktop.org/mime-apps-spec
// Only the lines of what was chosen are written, in the file of the person.
class Defaults : public QObject {
    Q_OBJECT
    // The groups of data/filetypes.json: "id", "icon", "app", "others" (the types that open with another application) and "types".
    Q_PROPERTY(QVariantList kinds READ kinds NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    // "locked" when the file belongs to the configuration, "other" when another program wrote in it before the way back.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    explicit Defaults(QObject *parent = nullptr);

    QVariantList kinds() const { return m_kinds; }
    bool canUndo() const { return !m_before.isEmpty(); }
    QString problem() const { return m_problem; }

    // Reads the applications and the files again.
    Q_INVOKABLE void refresh();
    // The types with this extension or this name, even the ones that are in no group.
    Q_INVOKABLE QVariantList search(const QString &text) const;
    // The applications made for a group, with the number of its types that they open.
    Q_INVOKABLE QVariantList choices(const QString &kind) const;
    // Every application for one type: the ones made for it first ("fits").
    Q_INVOKABLE QVariantList choicesFor(const QString &type) const;
    // A whole group: only the types that this application knows, the others stay as they are.
    Q_INVOKABLE void chooseKind(const QString &kind, const QString &app);
    Q_INVOKABLE void choose(const QString &type, const QString &app);
    Q_INVOKABLE void undo();

    // One line of a mimeapps.list. The rest of the text stays as it is. An empty value removes the line.
    static QString withEntry(const QString &text, const QString &group, const QString &type, const QStringList &apps);

signals:
    void changed();

private:
    struct App {
        QString id; // with .desktop, as it is in the files
        QString name;
        QString icon;
        QStringList types;
        bool shown = true;
    };
    struct File {
        QString path;
        QHash<QString, QStringList> chosen;
        QHash<QString, QStringList> added;
        QHash<QString, QStringList> removed;
    };
    struct Kind {
        QString id;
        QString icon;
        QStringList types;
    };
    struct Before {
        QString path;
        QString old;
        QString now;
        bool existed;
    };

    QStringList names(const QString &type) const; // with its other names
    QStringList family(const QString &type) const; // with the types it is made from
    bool fits(const App &app, const QString &type) const;
    QString current(const QString &type, bool *chosen) const;
    const App *find(const QString &id) const;
    QVariantMap describe(const QString &type) const;
    QVariantMap describe(const App &app) const;
    void write(const QStringList &types, const QString &app);

    QMimeDatabase m_types;
    QList<App> m_apps;
    QHash<QString, qsizetype> m_places; // in m_apps
    QList<File> m_files; // the first ones win
    QList<Kind> m_groups;
    QVariantList m_kinds;
    QList<Before> m_before;
    QString m_problem;
};
