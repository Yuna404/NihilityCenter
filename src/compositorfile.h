#pragma once

#include "configtext.h"

#include <QJsonObject>

#include <memory>

// One setting: where it is in the files, and what it accepts.
struct Setting {
    QString id;
    QString type; // "bool", "int", "float", "enum", "string" or "color"
    QStringList path;
    // Niri only. "" for "name value", "flag" for a name alone, "state" for on or off in a section,
    // "only" when nothing else can be beside it, "corner" for the corners, "word" for a yes that is written with a word
    QString kind;
    QString word;
    QVariant fallback; // of the compositor
    bool opposite = false;
};

// The settings files of a compositor, as text. Nothing is written on the disk here: the changed texts are in changed().
// What the person wrote stays as it is, with the comments and the order.
class CompositorFile {
public:
    // What a rule does: id, value. An invalid value takes it away.
    using Effects = QList<QPair<Setting, QVariant>>;
    struct Rule {
        QStringList apps; // regular expressions
        QStringList titles;
        QStringList other; // conditions that are not shown in detail
        QVariantMap effects;
        int hidden = 0; // settings of the rule that the application does not know
        bool single = false; // its applications and its title can be changed
    };
    struct Shortcut {
        QString keys;
        QString action;
        bool command = false;
    };

    static std::unique_ptr<CompositorFile> open(bool niri, const QString &root);
    explicit CompositorFile(const QString &root) : m_root(root) { }
    virtual ~CompositorFile() = default;

    // The texts that are not the ones of the disk anymore.
    const QMap<QString, QString> &changed() const { return m_changed; }
    bool failed() const { return m_failed; }

    virtual QVariant get(const Setting &setting) = 0; // invalid when the files do not say
    virtual void set(const Setting &setting, const QVariant &value) = 0;

    virtual QList<Rule> rules(const QList<Setting> &known) = 0;
    // At the end, so it wins.
    virtual void addRule(const QStringList &apps, const QString &title, const Effects &effects) = 0;
    virtual void changeRule(int index, const Effects &effects) = 0;
    virtual void matchRule(int index, const QStringList &apps, const QString &title) = 0;
    virtual void removeRule(int index) = 0;

    // The screen of the notifications of Steam, in the rule that already places them, or in a new one.
    void sendToasts(const QList<Setting> &known, const Setting &output, const QString &screen);

    virtual QStringList startup() = 0;
    virtual void addStartup(const QString &command) = 0;
    virtual void removeStartup(int index) = 0;

    virtual QMap<QString, QString> environment() = 0;
    virtual void setEnvironment(const QString &name, const QString &value) = 0; // a null value takes it away

    virtual QList<Shortcut> shortcuts() = 0;
    virtual void setShortcut(const QString &keys, const QString &action, bool command) = 0;
    virtual void removeShortcut(const QString &keys) = 0;

    // The same keys, whatever their order and their capitals.
    static QString chord(const QString &keys);

protected:
    QString text(const QString &path);
    void put(const QString &path, const QString &text);
    // Written again by matugen or a shell: a change there would not stay.
    bool generated(const QString &path) const;
    // Takes a piece away, with its line when nothing else is on it.
    static void cut(QString *text, qsizetype from, qsizetype to);

    const QString m_root;
    bool m_failed = false;

private:
    QMap<QString, QString> m_texts;
    QMap<QString, QString> m_changed;
};
