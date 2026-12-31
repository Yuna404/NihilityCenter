#pragma once

#include "compositorfile.h"

#include <QObject>
#include <QQueue>
#include <QVariant>

#include <functional>

// The settings of Niri or Umbriel. A change is written at once in the files of the person: the compositor reads them again by itself.
// When it finds an error, the files go back as they were.
class Compositor : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    // Page: list of settings, with "id", "group", "type", "from", "to", "step", "choices", "fallback"
    Q_PROPERTY(QVariantMap pages READ pages NOTIFY loaded)
    Q_PROPERTY(QVariantMap values READ values NOTIFY changed)
    Q_PROPERTY(QVariantList effects READ effects NOTIFY loaded) // what a rule can do
    Q_PROPERTY(QVariantList actions READ actions NOTIFY loaded) // what a shortcut can do
    Q_PROPERTY(QVariantList rules READ rules NOTIFY changed)
    Q_PROPERTY(QStringList startup READ startup NOTIFY changed)
    Q_PROPERTY(QVariantList environment READ environment NOTIFY changed)
    Q_PROPERTY(QVariantList shortcuts READ shortcuts NOTIFY changed)
    Q_PROPERTY(QVariantList windows READ windows NOTIFY windowsChanged) // the open ones
    Q_PROPERTY(QVariantList apps READ apps NOTIFY loaded)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    // "", "locked", "broken", "refused", "other" or "moved"
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    // Nihility Center has a rule that blurs what is behind it.
    Q_PROPERTY(bool blurred READ blurred NOTIFY changed)

public:
    // The compositor that runs, or empty names.
    Compositor(const QString &name, const QString &socket, QObject *parent = nullptr);
    ~Compositor() override;

    bool available() const { return !m_name.isEmpty(); }
    QString name() const { return m_name; }
    bool ready() const { return m_ready; }
    QVariantMap pages() const { return m_pages; }
    QVariantMap values() const { return m_state.values; }
    QVariantList effects() const { return m_effects; }
    QVariantList actions() const { return m_actions; }
    QVariantList rules() const { return m_state.rules; }
    QStringList startup() const { return m_state.startup; }
    QVariantList environment() const { return m_state.environment; }
    QVariantList shortcuts() const { return m_state.shortcuts; }
    QVariantList windows() const { return m_windows; }
    QVariantList apps() const { return m_apps; }
    bool canUndo() const { return !m_history.isEmpty(); }
    QString problem() const { return m_problem; }
    bool blurred() const; // behind every application of the family

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void refreshWindows();
    Q_INVOKABLE void set(const QString &id, const QVariant &value);
    // One application or title, as the window gives it: the rule is for exactly this one.
    Q_INVOKABLE void blurUs();
    Q_INVOKABLE void addRule(const QString &app, const QString &title, const QVariantMap &effects);
    // An empty value takes the effect away.
    Q_INVOKABLE void changeRule(int index, const QString &effect, const QVariant &value);
    // Regular expressions.
    Q_INVOKABLE void matchRule(int index, const QString &app, const QString &title);
    Q_INVOKABLE void removeRule(int index);
    Q_INVOKABLE void addStartup(const QString &command);
    Q_INVOKABLE void removeStartup(int index);
    Q_INVOKABLE void setEnvironment(const QString &name, const QString &value);
    Q_INVOKABLE void removeEnvironment(const QString &name);
    Q_INVOKABLE void setShortcut(const QString &old, const QString &keys, const QString &action, bool command);
    Q_INVOKABLE void removeShortcut(const QString &keys);
    // The shortcut that already uses these keys, or nothing.
    Q_INVOKABLE QString taken(const QString &keys) const;
    Q_INVOKABLE void undo();
    Q_INVOKABLE void openFolder() const;
    // The name of the application, without the signs of its regular expression.
    Q_INVOKABLE static QString plain(const QString &expression);

    // Without the threads, for the checks: does the job in the files and gives the problem.
    using Job = std::function<void(CompositorFile &)>;
    using Files = QMap<QString, QPair<QString, QString>>; // before, after. A null text is a file that is not there.
    static void putBack(Files *files);
    static QString work(bool niri, const QString &root, const Job &job, Files *files);

signals:
    void loaded();
    void changed();
    void windowsChanged();

private:
    bool blurs(const QString &app) const;
    struct State {
        QVariantMap values;
        QVariantList rules;
        QStringList startup;
        QVariantList environment;
        QVariantList shortcuts;
        bool failed = false;
    };
    struct Catalog {
        QVariantMap pages;
        QVariantList effects;
        QVariantList actions;
        QVariantList apps;
        QList<Setting> settings;
        QList<Setting> rules;
    };
    struct Result {
        QString problem;
        Files files;
        State state;
    };

    static Catalog describe(bool niri);
    static State look(bool niri, const QList<Setting> &settings, const QList<Setting> &rules);
    static int errors(bool niri, const QString &root);
    bool niri() const { return m_name == QLatin1String("Niri"); }
    Setting effect(const QString &id) const;
    void change(int index, const Job &job);
    void change(const Job &job, const std::function<bool(const State &)> &kept = {});
    void next();
    void finish(const Result &result);

    struct Wish {
        Job job;
        std::function<bool(const State &)> kept; // tells if the compositor will really use it
        bool back = false; // takes the last change away
        int rule = -1; // the rule it is about, with its windows
        QVariantMap expected = {};
    };

    QString m_name;
    QString m_socket;
    bool m_loading = false;
    bool m_ready = false;
    bool m_busy = false;
    QVariantMap m_pages;
    QVariantList m_effects;
    QVariantList m_actions;
    QVariantList m_apps;
    QVariantList m_windows;
    QList<Setting> m_settings;
    QList<Setting> m_ruleSettings;
    State m_state;
    QString m_problem;
    QQueue<Wish> m_wishes;
    QList<Files> m_history;
};
