#include "app.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocalSocket>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QQmlContext>
#include <QQmlNetworkAccessManagerFactory>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QWindow>

#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

QString imageFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/images"_s;
}

// The pictures of the applications on screen. They are deleted when the window closes.
class ImageCache : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager *create(QObject *parent) override
    {
        auto *manager = new QNetworkAccessManager(parent);
        auto *cache = new QNetworkDiskCache(manager);
        cache->setCacheDirectory(imageFolder());
        cache->setMaximumCacheSize(60 * 1024 * 1024);
        manager->setCache(cache);
        return manager;
    }
};

ImageCache images;

QString text(const char *english, const char *french)
{
    return QString::fromUtf8(QLocale().language() == QLocale::French ? french : english);
}

} // namespace

Application::Application(const Setup &setup, QObject *parent)
    : QObject(parent)
    , m_channels(setup.flake)
    , m_catalog(setup.flake, setup.flathubReady(), &m_channels)
    , m_store(setup, &m_channels)
    , m_backups(&m_store)
    , m_appImages(&m_store)
    , m_leftovers(&m_store, &m_appImages)
    , m_pictures(&m_store)
    , m_services(setup.missing, setup.sessions)
    , m_compositor(m_screens.compositor(), m_screens.socket())
    , m_updates(setup.flake)
    , m_wizard(&m_store, !setup.valid() && setup.flake.isEmpty())
{
    m_open = m_menu.addAction(QString());
    connect(m_open, &QAction::triggered, this, &Application::open);
    m_menu.addSeparator();
    m_quit = m_menu.addAction(QString());
    connect(m_quit, &QAction::triggered, this, &Application::quit);

    connect(&m_appImages, &AppImages::stateChanged, this, [this] {
        const QString state = m_appImages.state();
        if (m_engine || (state != "done"_L1 && state != "failed"_L1))
            return;
        if (state == "done"_L1)
            m_tray.showMessage(m_appImages.subject(), text("The application is in your menu.", "L'application est dans ton menu."));
        else
            m_tray.showMessage(m_appImages.subject(), text("The installation failed.", "L'installation a échoué."), QSystemTrayIcon::Warning);
        QTimer::singleShot(15000, this, &Application::restart);
    });

    connect(&m_pictures, &Pictures::homepagesWanted, this, [this](const QStringList &keys) {
        // An installed application can be missing in the channel on screen.
        QHash<QString, QStringList> asked;
        for (const QString &key : keys)
            asked[m_store.managed().contains(key) ? m_channels.shown(m_store.channel(key)) : m_channels.active()] << key;
        for (auto it = asked.cbegin(); it != asked.cend(); ++it)
            m_store.examine(it.value(), it.key());
    });
    connect(&m_store, &Store::examined, this, [this](const QStringList &keys, const QString &, const QVariantMap &details) { m_pictures.answer(keys, details); });

    connect(&m_store, &Store::stateChanged, this, [this] {
        if (m_store.state() == "done"_L1 && m_store.task() == "compression"_L1)
            m_storage.keepCompression(m_store.log());
        if (m_store.state() == "done"_L1 && (m_store.updating() || m_store.rebuilding()))
            m_renewed = true;
    });
    connect(&m_leftovers, &Leftovers::changed, this, [this] {
        if (!m_engine && !m_leftovers.erasing())
            QTimer::singleShot(15000, this, &Application::restart);
    });

    // The picture itself, not its name: the bar cannot find the name of a program that is not installed.
    const QIcon drawing(u":/qt/qml/NihilityCenter/data/nihility-center.svg"_s);
    QIcon icon;
    for (const int size : { 22, 32 })
        icon.addPixmap(drawing.pixmap(QSize(size, size), 1.0));
    m_tray.setIcon(icon);
    m_tray.setToolTip(u"Nihility Center"_s);
    m_tray.setContextMenu(&m_menu);
    connect(&m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger)
            toggle();
    });
    connect(&m_tray, &QSystemTrayIcon::messageClicked, this, &Application::open);
    connect(&m_store, &Store::stateChanged, this, &Application::notify);
    connect(&m_theme, &Theme::languageChanged, this, &Application::translate);
    translate();

    // The installed flakes: soon after the start, then four times a day.
    connect(&m_flakes, &Flakes::watched, this, &Application::tell);
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &Application::watch);
    timer->start(std::chrono::hours(6));
    QTimer::singleShot(std::chrono::minutes(1), this, &Application::watch);
}

Application::~Application()
{
    if (!m_engine)
        return;
    m_engine.reset();
    QDir(imageFolder()).removeRecursively();
}

bool Application::start(bool hidden)
{
    const QString name = u"nihility-center-"_s + qEnvironmentVariable("USER");
    QLocalSocket other;
    other.connectToServer(name);
    if (other.waitForConnected(300)) {
        other.write("open");
        other.waitForBytesWritten(300);
        return false;
    }
    QLocalServer::removeServer(name);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    m_server.listen(name);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        m_server.nextPendingConnection()->deleteLater();
        open();
    });

    m_store.recover();
    m_appImages.start();
    m_tray.show();
    if (!hidden || !QSystemTrayIcon::isSystemTrayAvailable())
        open();
    return true;
}

// ---- Window ---- //

void Application::open()
{
    if (m_engine) {
        for (QObject *object : m_engine->rootObjects())
            if (auto *window = qobject_cast<QWindow *>(object)) {
                window->show();
                window->raise();
                window->requestActivate();
            }
        return;
    }
    QDir(imageFolder()).removeRecursively();
    if (m_wizard.needed())
        m_wizard.scan();
    else {
        m_channels.check();
        m_catalog.load();
    }
    m_engine = std::make_unique<QQmlApplicationEngine>();
    m_engine->setNetworkAccessManagerFactory(&images);
    m_engine->rootContext()->setContextProperties({
        { u"app"_s, QVariant::fromValue<QObject *>(this) },
        { u"channels"_s, QVariant::fromValue<QObject *>(&m_channels) },
        { u"catalog"_s, QVariant::fromValue<QObject *>(&m_catalog) },
        { u"store"_s, QVariant::fromValue<QObject *>(&m_store) },
        { u"backups"_s, QVariant::fromValue<QObject *>(&m_backups) },
        { u"storage"_s, QVariant::fromValue<QObject *>(&m_storage) },
        { u"appimages"_s, QVariant::fromValue<QObject *>(&m_appImages) },
        { u"leftovers"_s, QVariant::fromValue<QObject *>(&m_leftovers) },
        { u"flakes"_s, QVariant::fromValue<QObject *>(&m_flakes) },
        { u"pictures"_s, QVariant::fromValue<QObject *>(&m_pictures) },
        { u"trial"_s, QVariant::fromValue<QObject *>(&m_trial) },
        { u"services"_s, QVariant::fromValue<QObject *>(&m_services) },
        { u"screens"_s, QVariant::fromValue<QObject *>(&m_screens) },
        { u"compositor"_s, QVariant::fromValue<QObject *>(&m_compositor) },
        { u"permissions"_s, QVariant::fromValue<QObject *>(&m_permissions) },
        { u"updates"_s, QVariant::fromValue<QObject *>(&m_updates) },
        { u"wizard"_s, QVariant::fromValue<QObject *>(&m_wizard) },
        { u"computer"_s, QVariant::fromValue<QObject *>(&m_computer) },
        { u"theme"_s, QVariant::fromValue<QObject *>(&m_theme) },
    });
    m_engine->loadFromModule("NihilityCenter", "Main");
    if (m_engine->rootObjects().isEmpty())
        QMetaObject::invokeMethod(qApp, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    m_store.reload();
}

void Application::toggle()
{
    if (m_engine)
        closeWindow();
    else
        open();
}

void Application::quit()
{
    // Not QCoreApplication::quit(): the window refuses to close, and that would cancel it.
    if (m_store.installing())
        QMetaObject::invokeMethod(this, &Application::release, Qt::QueuedConnection);
    else
        QCoreApplication::exit(0);
}

// Called by the window: it waits for the end of the click that closed it.
void Application::closeWindow()
{
    // Before the first start is finished, there is nothing to keep in the tray.
    const QString state = m_store.state();
    if (m_wizard.needed() && !m_store.busy() && state != "done"_L1) {
        quit();
        return;
    }
    if (!QSystemTrayIcon::isSystemTrayAvailable() && !m_store.installing()) {
        quit();
        return;
    }
    QMetaObject::invokeMethod(this, &Application::release, Qt::QueuedConnection);
}

void Application::release()
{
    if (!m_engine)
        return;
    m_engine.reset();
    m_screens.cancel();
    m_trial.cancel();
    m_services.cancel();
    m_catalog.unload();
    QDir(imageFolder()).removeRecursively();
    m_released = true;
    restart();
}

// Qt keeps most of its memory after a window: a fresh start only holds the tray icon.
// Waits for the end of a rebuild, and keeps the changes that are not applied yet.
void Application::restart()
{
    if (!m_released || m_engine || m_store.pendingCount() > 0 || m_store.busy() || m_appImages.busy() || m_backups.saving() || m_leftovers.erasing() || m_storage.measuring())
        return;
    launch(true);
}

// Queued: the button that calls it belongs to the window that disappears.
void Application::finishSetup()
{
    QMetaObject::invokeMethod(this, [this] {
        m_engine.reset();
        launch(false);
    }, Qt::QueuedConnection);
}

void Application::startAgain()
{
    if (m_store.busy() || m_store.pendingCount() > 0 || m_appImages.busy() || m_backups.saving() || m_leftovers.erasing() || m_storage.measuring())
        return;
    m_trial.cancel();
    m_services.cancel();
    finishSetup();
}

QString Application::installed() const
{
    return u"/etc/profiles/per-user/"_s + (m_wizard.needed() ? m_wizard.user() : qEnvironmentVariable("USER")) + u"/bin/nihility-center"_s;
}

bool Application::renew()
{
    const QString other = QFileInfo(installed()).canonicalPath();
    if (other.isEmpty() || other == QFileInfo(QCoreApplication::applicationFilePath()).canonicalPath())
        return false;
    startAgain();
    return true;
}

void Application::launch(bool hidden)
{
    m_screens.cancel();
    QString program = QCoreApplication::applicationFilePath();
    if ((m_renewed || m_wizard.needed()) && QFileInfo(installed()).isExecutable()) {
        program = installed();
        // The new one comes with its own.
        for (const char *name : { "NIHILITY_CENTER_ACTIVATE", "NIHILITY_CENTER_BACKUP", "NIHILITY_CENTER_CLEAN" })
            qunsetenv(name);
    }
    QStringList arguments = QCoreApplication::arguments();
    arguments.removeAll(u"--hidden"_s);
    if (hidden)
        arguments << u"--hidden"_s;
    QList<QByteArray> texts;
    for (const QString &argument : std::as_const(arguments))
        texts << argument.toLocal8Bit();
    QList<char *> pointers;
    for (QByteArray &item : texts)
        pointers << item.data();
    pointers << nullptr;
    ::execv(QFile::encodeName(program).constData(), pointers.data());
}

// ---- Tray ---- //

void Application::watch()
{
    if (m_store.configured() && !m_store.busy())
        m_flakes.watch(m_store.flakes(), m_store.branches());
}

// Each news is told once, even after a restart of the application.
void Application::tell()
{
    QSettings file(QStandardPaths::writableLocation(QStandardPaths::StateLocation) + u"/told.ini"_s, QSettings::IniFormat);
    const QStringList news = m_flakes.news();
    const QStringList told = file.value(u"news"_s).toStringList();
    QStringList fresh;
    for (const QString &item : news)
        if (!told.contains(item))
            fresh << item;
    if (fresh.isEmpty())
        return;
    file.setValue(u"news"_s, news);
    if (!fresh.filter(u"gone "_s).isEmpty())
        m_tray.showMessage(u"Nihility Center"_s, text("A flake cannot be found anymore. Open Flakes, then Installed.", "Un flake est introuvable. Ouvre Flakes, puis Installés."),
            QSystemTrayIcon::Warning);
    else
        m_tray.showMessage(u"Nihility Center"_s, text("Some of your flakes have something new.", "Il y a du nouveau pour tes flakes."));
}

void Application::translate()
{
    m_open->setText(text("Open Nihility Center", "Ouvrir Nihility Center"));
    m_quit->setText(text("Quit", "Quitter"));
    m_catalog.translate();
    m_updates.translate();
}

// The result of a rebuild is shown even when the window is closed.
void Application::notify()
{
    const QString state = m_store.state();
    m_quit->setEnabled(!m_store.installing());
    if (m_engine)
        return;
    if (m_store.task() == "compression"_L1) {
        if (state == "done"_L1)
            m_tray.showMessage(u"Nihility Center"_s, text("The compression is measured.", "La compression est mesurée."));
    } else if (state == "done"_L1 && m_store.updating())
        m_tray.showMessage(u"Nihility Center"_s, text("NihilityOS changed its version.", "NihilityOS a changé de version."));
    else if (state == "done"_L1 && m_store.rebuilding())
        m_tray.showMessage(u"Nihility Center"_s, text("Your system is rebuilt.", "Ton système est reconstruit."));
    else if (state == "done"_L1 && !m_store.task().isEmpty())
        m_tray.showMessage(u"Nihility Center"_s, text("The Nix store is clean.", "Le ménage du store Nix est terminé."));
    else if (state == "failed"_L1 && !m_store.task().isEmpty() && !m_store.updating() && !m_store.rebuilding())
        m_tray.showMessage(u"Nihility Center"_s, text("The clean-up stopped. Open Nihility Center to know more.", "Le nettoyage s'est arrêté. Ouvre Nihility Center pour en savoir plus."),
            QSystemTrayIcon::Warning);
    else if (state == "done"_L1 && !m_store.skipped().isEmpty())
        m_tray.showMessage(u"Nihility Center"_s, text("Done, but some updates were left out.", "Terminé, mais des mises à jour ont été laissées de côté."),
            QSystemTrayIcon::Warning);
    else if (state == "done"_L1)
        m_tray.showMessage(u"Nihility Center"_s, m_store.restoring() ? text("Your configuration is back.", "Ta config est restaurée.") : text("Your applications are ready.", "Tes applications sont prêtes."));
    else if (state == "reboot"_L1)
        m_tray.showMessage(u"Nihility Center"_s, text("Restart the computer to finish.", "Redémarre l'ordinateur pour terminer."));
    else if (state == "password"_L1 && !m_store.checking())
        m_tray.showMessage(u"Nihility Center"_s, text("Open Nihility Center to enter your password.", "Ouvre Nihility Center pour entrer ton mot de passe."));
    else if (state == "failed"_L1 && m_store.problem() == "half"_L1)
        m_tray.showMessage(u"Nihility Center"_s, text("The backup runs, but its files could not be copied.", "La sauvegarde tourne, mais ses fichiers n'ont pas pu être copiés."),
            QSystemTrayIcon::Warning);
    else if (state == "failed"_L1)
        m_tray.showMessage(u"Nihility Center"_s, text("The change failed, nothing was modified.", "Le changement a échoué, rien n'a été modifié."),
            QSystemTrayIcon::Warning);
    // Leaves the time to read the message.
    if (!m_store.busy())
        QTimer::singleShot(15000, this, &Application::restart);
}
