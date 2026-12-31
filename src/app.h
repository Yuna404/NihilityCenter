#pragma once

#include "appimages.h"
#include "backups.h"
#include "catalog.h"
#include "channels.h"
#include "compositor.h"
#include "computer.h"
#include "flakes.h"
#include "leftovers.h"
#include "permissions.h"
#include "pictures.h"
#include "screens.h"
#include "services.h"
#include "storage.h"
#include "store.h"
#include "theme.h"
#include "trial.h"
#include "updates.h"
#include "wizard.h"

#include <QLocalServer>
#include <QMenu>
#include <QQmlApplicationEngine>
#include <QSystemTrayIcon>

#include <memory>

// The window and the tray icon. A hidden window is destroyed, only the tray icon stays in memory.
class Application : public QObject {
    Q_OBJECT

public:
    explicit Application(const Setup &setup, QObject *parent = nullptr);
    ~Application() override;

    // False when Nihility Center already runs: its window is opened instead.
    bool start(bool hidden);
    Q_INVOKABLE void closeWindow();
    // Tray icon included. An installation is never cut: then only the window closes.
    Q_INVOKABLE void quit();
    // After the first start: opens the store that the new system just installed.
    Q_INVOKABLE void finishSetup();
    // Flatpak was just added or removed: the catalogue is made again with the new system.
    Q_INVOKABLE void startAgain();
    // After an update of NihilityOS: true when it brought another Nihility Center, which opens.
    Q_INVOKABLE bool renew();

private:
    void open();
    void toggle();
    void release();
    void restart();
    void launch(bool hidden);
    QString installed() const;
    void notify();
    void watch();
    void tell();
    void translate();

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
    Updates m_updates;
    Wizard m_wizard;
    Theme m_theme;
    Computer m_computer;
    Storage m_storage;
    QLocalServer m_server;
    QSystemTrayIcon m_tray;
    QMenu m_menu;
    bool m_released = false;
    bool m_renewed = false; // an update of NihilityOS can bring another Nihility Center
    QAction *m_open = nullptr;
    QAction *m_quit = nullptr;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
};
