#pragma once

#include "appimages.h"
#include "backups.h"
#include "catalog.h"
#include "channels.h"
#include "compositor.h"
#include "computer.h"
#include "crash.h"
#include "defaults.h"
#include "flakes.h"
#include "gaming.h"
#include "keeper.h"
#include "recap.h"
#include "shaders.h"
#include "health.h"
#include "leftovers.h"
#include "news.h"
#include "permissions.h"
#include "pointers.h"
#include "pictures.h"
#include "protons.h"
#include "report.h"
#include "screens.h"
#include "services.h"
#include "storage.h"
#include "store.h"
#include "suite.h"
#include "theme.h"
#include "templates.h"
#include "iconthemes.h"
#include "looks.h"
#include "trial.h"
#include "updates.h"
#include "wizard.h"

#include <QDBusUnixFileDescriptor>
#include <QLocalServer>
#include <QMenu>
#include <QQmlApplicationEngine>
#include <QSystemTrayIcon>

#include <memory>

// The window and the tray icon. A hidden window is destroyed, only the tray icon stays in memory.
// Nihility Center always keeps its icon. The others leave with their window, or at the end of their work.
class Application : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString logo READ logo CONSTANT)
    // The other applications of the family: id, name, logo.
    Q_PROPERTY(QVariantList others READ others CONSTANT)
    // The page to show first, empty for the usual one.
    Q_PROPERTY(QString page READ page CONSTANT)

public:
    explicit Application(const Setup &setup, const Member &self, QObject *parent = nullptr);
    ~Application() override;

    QString id() const { return m_self.id; }
    QString name() const { return m_self.name; }
    QString logo() const { return QStringLiteral("qrc") + logo(m_self.id); }
    QVariantList others() const;
    QString page() const { return m_page; }
    static QString logo(const QString &id);
    // Nihility Hello was already closed once: it does not come back by itself.
    static bool greeted();

    // False when it already runs: its window is opened instead.
    bool start(bool hidden, const QString &page);
    Q_INVOKABLE void openOther(const QString &id, const QString &page = {}, const QString &allowed = {});
    Q_INVOKABLE void closeWindow();
    // Tray icon included. An installation is never cut: then only the window closes.
    Q_INVOKABLE void quit();
    // After the first start: opens the store that the new system just installed.
    Q_INVOKABLE void finishSetup();
    // Flatpak was just added or removed: the catalogue is made again with the new system.
    Q_INVOKABLE void startAgain();
    // After an update of NihilityOS: true when it brought another version of this application, which opens.
    Q_INVOKABLE bool renew();

signals:
    void pageAsked(const QString &page);

private:
    void open(const QString &page = {});
    bool resident() const { return m_self.id == Suite::center; }
    bool working() const;
    void follow();
    void refresh();
    void toggle();
    void greet() const;
    void release();
    void restart();
    void launch(bool hidden, const QString &page = {});
    QString installed(const QString &id) const;
    QByteArray configuration() const;
    void notify();
    void watch();
    void tell();
    bool seen() const;
    void say(const QString &title, const QString &message, QSystemTrayIcon::MessageIcon icon = QSystemTrayIcon::Information);
    void stayAwake();
    void keepClipboard();
    void translate();

    const Member m_self;
    QString m_page;
    Channels m_channels;
    Catalog m_catalog;
    Store m_store;
    Backups m_backups;
    AppImages m_appImages;
    Leftovers m_leftovers;
    Flakes m_flakes;
    Pictures m_pictures;
    Trial m_trial;
    Permissions m_permissions;
    Services m_services;
    Screens m_screens;
    Compositor m_compositor;
    Templates m_templates;
    Pointers m_pointers;
    IconThemes m_iconThemes { m_templates.shell() };
    Looks m_looks { m_templates.shell(), { m_compositor.name(), [this] { return m_compositor.look(); }, [this](const QVariantMap &values, bool foreign) { return m_compositor.wear(values, foreign); } } };
    Updates m_updates;
    Report m_report;
    Protons m_protons;
    Gaming m_gaming;
    Recap m_recap;
    Crash m_crash;
    Shaders m_shaders;
    Wizard m_wizard;
    Theme m_theme;
    Computer m_computer;
    Health m_health;
    Defaults m_defaults;
    Keeper m_keeper;
    Storage m_storage;
    QLocalServer m_server;
    QSystemTrayIcon m_tray;
    QMenu m_menu;
    bool m_called = false; // a message was shown while the window was open somewhere else
    QDBusUnixFileDescriptor m_awake; // the computer does not sleep as long as it is there
    bool m_released = false;
    bool m_renewed = false; // an update of NihilityOS can bring another version of this application
    bool m_stale = false; // another application changed the system: what this one read at its start is old
    QString m_config;
    QByteArray m_known; // the content of m_config at the start
    QString m_program; // the installed version at the start
    Message m_message; // about the flakes
    QAction *m_open = nullptr;
    QAction *m_quit = nullptr;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
};
