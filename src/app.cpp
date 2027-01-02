#include "app.h"

#include "news.h"

#include "icons.h"

#include <QApplication>
#include <QClipboard>
#include <QDBusConnection>
#include <QDBusReply>
#include <QDir>
#include <QFileInfo>
#include <QLocalSocket>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QProcess>
#include <QQmlContext>
#include <QQmlNetworkAccessManagerFactory>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QWindow>
#include <qpa/qplatformwindow_p.h>

#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

// One for each application of the family: they delete it when they close.
QString imageFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/images-"_s + QGuiApplication::desktopFileName();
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

Application::Application(const Setup &setup, const Member &self, QObject *parent)
    : QObject(parent)
    , m_self(self)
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
    , m_report(&m_store, &m_updates)
    , m_wizard(&m_store, !setup.valid() && setup.flake.isEmpty())
    , m_config(setup.config)
    , m_known(configuration())
    , m_program(QFileInfo(installed(self.id)).canonicalPath())
{
    connect(&m_store, &Store::elsewhere, this, &Application::follow);
    connect(&m_store, &Store::stateChanged, this, &Application::refresh, Qt::QueuedConnection);
    connect(&m_store, &Store::changed, this, &Application::refresh, Qt::QueuedConnection);
    connect(&m_backups, &Backups::saved, this, [this] { QTimer::singleShot(1000, this, &Application::restart); });

    m_open = m_menu.addAction(QString());
    connect(m_open, &QAction::triggered, this, [this] { open(); });
    m_menu.addSeparator();
    m_quit = m_menu.addAction(QString());
    connect(m_quit, &QAction::triggered, this, &Application::quit);

    connect(&m_appImages, &AppImages::stateChanged, this, [this] {
        const QString state = m_appImages.state();
        if (seen() || (state != "done"_L1 && state != "failed"_L1))
            return;
        if (state == "done"_L1)
            say(m_appImages.subject(), text("The application is in your menu.", "L'application est dans ton menu."));
        else
            say(m_appImages.subject(), text("The installation failed.", "L'installation a échoué."), QSystemTrayIcon::Warning);
        QTimer::singleShot(15000, this, &Application::restart);
    });

    connect(&m_protons, &Protons::stateChanged, this, [this] {
        const QString state = m_protons.state();
        if (seen() || (state != "done"_L1 && state != "failed"_L1))
            return;
        if (state == "done"_L1)
            say(m_self.name, m_protons.renewing() ? text("Your Proton is up to date.", "Ton Proton est à jour.") : text("Your Proton is installed. Restart Steam to see it.", "Ton Proton est installé. Redémarre Steam pour le voir."));
        else
            say(m_self.name, text("The Proton could not be installed.", "Le Proton n'a pas pu être installé."), QSystemTrayIcon::Warning);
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
        if (m_store.state() == "done"_L1 && (m_store.updating() || m_store.rebuilding() || m_store.switching() || m_store.sizing()))
            m_renewed = true;
    });
    connect(&m_leftovers, &Leftovers::changed, this, [this] {
        if (!m_engine && !m_leftovers.erasing())
            QTimer::singleShot(15000, this, &Application::restart);
    });

    // The picture itself, not its name: the bar cannot find the name of a program that is not installed.
    const QIcon drawing(logo(m_self.id));
    QIcon icon;
    for (const int size : { 22, 32 })
        icon.addPixmap(drawing.pixmap(QSize(size, size), 1.0));
    m_tray.setIcon(icon);
    m_tray.setToolTip(m_self.name);
    m_tray.setContextMenu(&m_menu);
    // The new one is used at once.
    connect(&m_pointers, &Pointers::finished, this, [this](const QStringList &themes) {
        m_compositor.set(u"cursorTheme"_s, themes.first());
        m_compositor.refreshPointers();
    });
    connect(&m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger)
            toggle();
    });
    connect(&m_tray, &QSystemTrayIcon::messageClicked, this, [this] { open(); });
    connect(&m_message, &Message::clicked, this, [this](const QString &token) { openOther(Suite::store, u"flakes/installed"_s, token); });
    connect(&m_message, &Message::muted, this, [this] { m_theme.setAnnounceFlakes(false); });
    connect(&m_store, &Store::stateChanged, this, &Application::notify);
    connect(&m_store, &Store::stateChanged, this, &Application::stayAwake);
    connect(&m_appImages, &AppImages::stateChanged, this, &Application::stayAwake);
    connect(&m_protons, &Protons::stateChanged, this, &Application::stayAwake);
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this](const QWindow *window) {
        if (!window || !m_called)
            return;
        m_called = false;
        if (!resident())
            m_tray.hide();
    });
    connect(&m_store, &Store::stateChanged, this, [this] {
        if (m_store.state() == "done"_L1)
            m_iconThemes.grant();
    });
    connect(qApp, &QCoreApplication::aboutToQuit, this, &Application::keepClipboard);
    connect(&m_theme, &Theme::languageChanged, this, &Application::translate);
    // Seen on its page: no message for this one.
    connect(&m_updates, &Updates::changed, this, [this] {
        if (m_updates.state() == "ready"_L1 && m_updates.fresh())
            News::remember(m_updates.version());
    });
    translate();

    if (!resident())
        return;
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

bool Application::start(bool hidden, const QString &page)
{
    const QString name = m_self.id + u'-' + qEnvironmentVariable("USER");
    QLocalSocket other;
    other.connectToServer(name);
    if (other.waitForConnected(300)) {
        // The right to come in front, that the launcher gives to the program that it starts.
        other.write("open " + page.toUtf8() + '\n' + qgetenv("XDG_ACTIVATION_TOKEN"));
        other.waitForBytesWritten(300);
        return false;
    }
    QLocalServer::removeServer(name);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    m_server.listen(name);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        QLocalSocket *client = m_server.nextPendingConnection();
        client->waitForReadyRead(200);
        const QList<QByteArray> lines = client->read(1000).split('\n');
        client->deleteLater();
        if (const QByteArray token = lines.value(1); !token.isEmpty())
            qputenv("XDG_ACTIVATION_TOKEN", token); // Qt takes it there
        open(QString::fromUtf8(lines.first()).section(u' ', 1));
    });

    m_store.recover();
    m_appImages.start();
    if (resident())
        m_tray.show();
    if (!hidden || !resident() || !QSystemTrayIcon::isSystemTrayAvailable())
        open(page);
    return true;
}

// ---- Window ---- //

void Application::open(const QString &page)
{
    if (m_engine) {
        for (QObject *object : m_engine->rootObjects())
            if (auto *window = qobject_cast<QWindow *>(object)) {
                window->show();
                window->raise();
                window->requestActivate();
            }
        if (!page.isEmpty())
            emit pageAsked(page);
        return;
    }
    m_page = page;
    if (!resident())
        m_tray.hide();
    QDir(imageFolder()).removeRecursively();
    if (m_wizard.needed())
        m_wizard.scan();
    else if (m_self.id == Suite::store) {
        m_channels.check();
        m_catalog.load();
    }
    m_engine = std::make_unique<QQmlApplicationEngine>();
    m_engine->setNetworkAccessManagerFactory(&images);
    m_engine->addImageProvider(u"app"_s, new AppIcons);
    m_engine->addImageProvider(u"pointer"_s, new PointerImages);
    m_engine->addImageProvider(u"folders"_s, new FolderImages);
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
        { u"windowsPointers"_s, QVariant::fromValue<QObject *>(&m_pointers) },
        { u"templates"_s, QVariant::fromValue<QObject *>(&m_templates) },
        { u"iconThemes"_s, QVariant::fromValue<QObject *>(&m_iconThemes) },
        { u"looks"_s, QVariant::fromValue<QObject *>(&m_looks) },
        { u"permissions"_s, QVariant::fromValue<QObject *>(&m_permissions) },
        { u"updates"_s, QVariant::fromValue<QObject *>(&m_updates) },
        { u"report"_s, QVariant::fromValue<QObject *>(&m_report) },
        { u"protons"_s, QVariant::fromValue<QObject *>(&m_protons) },
        { u"gaming"_s, QVariant::fromValue<QObject *>(&m_gaming) },
        { u"recap"_s, QVariant::fromValue<QObject *>(&m_recap) },
        { u"crash"_s, QVariant::fromValue<QObject *>(&m_crash) },
        { u"shaders"_s, QVariant::fromValue<QObject *>(&m_shaders) },
        { u"wizard"_s, QVariant::fromValue<QObject *>(&m_wizard) },
        { u"computer"_s, QVariant::fromValue<QObject *>(&m_computer) },
        { u"health"_s, QVariant::fromValue<QObject *>(&m_health) },
        { u"defaults"_s, QVariant::fromValue<QObject *>(&m_defaults) },
        { u"keeper"_s, QVariant::fromValue<QObject *>(&m_keeper) },
        { u"theme"_s, QVariant::fromValue<QObject *>(&m_theme) },
    });
    m_engine->loadFromModule("NihilityCenter", m_self.id == Suite::hello ? "Hello" : "Main");
    if (m_engine->rootObjects().isEmpty())
        QMetaObject::invokeMethod(qApp, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    m_store.reload();
}

bool Application::greeted()
{
    return QFileInfo::exists(QStandardPaths::writableLocation(QStandardPaths::StateLocation) + u"/greeted"_s);
}

void Application::greet() const
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::StateLocation);
    if (m_self.id == Suite::hello && QDir().mkpath(folder))
        QFile(folder + u"/greeted"_s).open(QIODevice::WriteOnly);
}

void Application::toggle()
{
    if (m_engine && !m_called)
        closeWindow();
    else
        open();
}

void Application::quit()
{
    greet();
    // Not QCoreApplication::quit(): the window refuses to close, and that would cancel it.
    if (m_store.installing())
        QMetaObject::invokeMethod(this, &Application::release, Qt::QueuedConnection);
    else
        QCoreApplication::exit(0);
}

// Called by the window: it waits for the end of the click that closed it.
void Application::closeWindow()
{
    greet();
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
    if (!resident() && working())
        m_tray.show();
    restart();
}

// Qt keeps most of its memory after a window: a fresh start only holds the tray icon.
// Waits for the end of a rebuild, and keeps the changes that are not applied yet.
void Application::restart()
{
    if ((!m_released && !m_stale) || m_engine || working())
        return;
    if (resident())
        launch(true);
    else
        QCoreApplication::exit(0);
}

bool Application::working() const
{
    return m_store.pendingCount() > 0 || m_store.busy() || m_appImages.busy() || m_appImages.unsaved() || m_protons.busy() || m_shaders.busy() || m_backups.saving() || m_leftovers.erasing() || m_storage.measuring() || m_storage.emptying();
}

// ---- Family ---- //

QString Application::logo(const QString &id)
{
    return u":/qt/qml/NihilityCenter/data/"_s + id + (id == Suite::center ? u".svg"_s : u"-app.svg"_s);
}

QVariantList Application::others() const
{
    QVariantList others;
    for (const Member &member : Suite::members)
        if (member.id != m_self.id)
            others << QVariantMap { { u"id"_s, member.id }, { u"name"_s, member.name }, { u"logo"_s, u"qrc:/qt/qml/NihilityCenter/data/"_s + member.id + u"-app.svg"_s } };
    return others;
}

// They are all in the folder of this one. After an update, the installed ones are newer.
void Application::openOther(const QString &id, const QString &page, const QString &allowed)
{
    QString program = QCoreApplication::applicationDirPath() + u'/' + id;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    if (m_renewed && QFileInfo(installed(id)).isExecutable()) {
        program = installed(id);
        for (const QString &name : { u"NIHILITY_CENTER_ACTIVATE"_s, u"NIHILITY_CENTER_BACKUP"_s, u"NIHILITY_CENTER_CLEAN"_s })
            environment.remove(name);
    }
    // Nihility Tools comes from another package.
    if (!QFileInfo(program).isExecutable())
        program = id;
    auto *process = new QProcess(this);
    process->setProgram(program);
    if (!page.isEmpty())
        process->setArguments({ u"--open"_s, page });
    auto start = [process, environment](const QString &token) mutable {
        if (!token.isEmpty())
            environment.insert(u"XDG_ACTIVATION_TOKEN"_s, token);
        process->setProcessEnvironment(environment);
        process->startDetached();
        process->deleteLater();
    };
    if (!allowed.isEmpty()) {
        start(allowed);
        return;
    }
    // Its window can be on another desktop: only the one in front can let it come.
    using namespace QNativeInterface::Private;
    QWindow *window = QGuiApplication::focusWindow();
    auto *front = window ? window->nativeInterface<QWaylandWindow>() : nullptr;
    const auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!front || !wayland) {
        start({});
        return;
    }
    connect(front, &QWaylandWindow::xdgActivationTokenCreated, process, start, Qt::SingleShotConnection);
    front->requestXdgActivationToken(wayland->lastInputSerial());
    QTimer::singleShot(500, process, [start]() mutable { start({}); }); // a desktop that never answers
}

QByteArray Application::configuration() const
{
    QFile file(m_config);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Another application of the family changed something: the list is read again. With another version of
// the system, this application starts again as soon as nothing would be lost.
void Application::follow()
{
    if (!m_store.busy())
        m_store.reload();
    const QString program = QFileInfo(installed(m_self.id)).canonicalPath();
    if (!program.isEmpty() && program != m_program)
        m_stale = m_renewed = true;
    if (configuration() != m_known)
        m_stale = true;
    refresh();
}

void Application::refresh()
{
    if (!m_stale || m_wizard.needed() || m_store.state() != "idle"_L1 || working())
        return;
    if (!m_engine) {
        restart();
        return;
    }
    const QList<QObject *> windows = m_engine->rootObjects();
    const QString page = windows.isEmpty() ? QString() : windows.first()->property("page").toString();
    m_stale = false;
    m_trial.cancel();
    m_services.cancel();
    m_engine.reset();
    launch(false, page);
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
    if (working())
        return;
    m_trial.cancel();
    m_services.cancel();
    finishSetup();
}

QString Application::installed(const QString &id) const
{
    return u"/etc/profiles/per-user/"_s + (m_wizard.needed() ? m_wizard.user() : qEnvironmentVariable("USER")) + u"/bin/"_s + id;
}

bool Application::renew()
{
    const QString other = QFileInfo(installed(m_self.id)).canonicalPath();
    if (other.isEmpty() || other == QFileInfo(QCoreApplication::applicationFilePath()).canonicalPath())
        return false;
    startAgain();
    return true;
}

// Wayland forgets a copied text when its application leaves: another program holds it.
void Application::keepClipboard()
{
    const QClipboard *clipboard = QGuiApplication::clipboard();
    const QByteArray text = clipboard->ownsClipboard() ? clipboard->text().toUtf8() : QByteArray();
    if (text.isEmpty() || QGuiApplication::platformName() != "wayland"_L1)
        return;
    QProcess copy;
    copy.setStandardOutputFile(QProcess::nullDevice());
    copy.setStandardErrorFile(QProcess::nullDevice());
    copy.start(u"wl-copy"_s, { u"--type"_s, u"text/plain"_s });
    copy.write(text);
    copy.closeWriteChannel();
    copy.waitForFinished(1000);
}

void Application::launch(bool hidden, const QString &page)
{
    keepClipboard();
    m_screens.cancel();
    QString program = QCoreApplication::applicationFilePath();
    if ((m_renewed || m_wizard.needed()) && QFileInfo(installed(m_self.id)).isExecutable()) {
        program = installed(m_self.id);
        // The new one comes with its own.
        for (const char *name : { "NIHILITY_CENTER_ACTIVATE", "NIHILITY_CENTER_BACKUP", "NIHILITY_CENTER_CLEAN" })
            qunsetenv(name);
    }
    QStringList arguments = QCoreApplication::arguments();
    arguments.removeAll(u"--hidden"_s);
    if (const qsizetype old = arguments.indexOf(u"--open"_s); old > 0)
        arguments.remove(old, std::min<qsizetype>(2, arguments.size() - old));
    if (!page.isEmpty())
        arguments << u"--open"_s << page;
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
    if (fresh.isEmpty() || !m_theme.announceFlakes())
        return;
    const bool gone = !fresh.filter(u"gone "_s).isEmpty();
    // Without a desktop that shows messages, the next look tries again.
    if (m_message.show(Suite::find(Suite::store).name, u"nihility-flakes"_s,
            gone ? text("A flake cannot be found anymore", "Un flake est introuvable") : text("There are updates for your flakes", "Il y a des mises à jour pour tes flakes"),
            text("Click to see them in Nihility Store.", "Clique pour les voir dans Nihility Store."), text("See", "Voir"), text("Do not tell me anymore", "Ne plus me prévenir")))
        file.setValue(u"news"_s, news);
}

void Application::translate()
{
    m_open->setText(text("Open %1", "Ouvrir %1").arg(m_self.name));
    m_quit->setText(text("Quit", "Quitter"));
    m_catalog.translate();
    m_updates.translate();
}

// The result of a rebuild is shown even when the window is closed.
// The window says it already, but it can be on another desktop.
bool Application::seen() const
{
    return m_engine && QGuiApplication::focusWindow();
}

void Application::say(const QString &title, const QString &message, QSystemTrayIcon::MessageIcon icon)
{
    m_called = bool(m_engine);
    m_tray.show(); // Qt says nothing without it
    m_tray.showMessage(title, message, icon);
}

// An update is long: the computer does not go to sleep by itself before its end.
void Application::stayAwake()
{
    if ((!m_store.busy() || m_store.state() == "password"_L1) && !m_appImages.busy() && !m_protons.busy()) {
        m_awake = QDBusUnixFileDescriptor();
        return;
    }
    if (m_awake.isValid())
        return;
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.login1"_s, u"/org/freedesktop/login1"_s, u"org.freedesktop.login1.Manager"_s, u"Inhibit"_s);
    call << u"sleep"_s << m_self.name << text("An installation is running", "Une installation est en cours") << u"block"_s;
    const QDBusReply<QDBusUnixFileDescriptor> reply = QDBusConnection::systemBus().call(call, QDBus::Block, 1000);
    if (reply.isValid())
        m_awake = reply.value();
}

void Application::notify()
{
    const QString state = m_store.state();
    m_quit->setEnabled(!m_store.installing());
    if (seen())
        return;
    if (m_store.task() == "compression"_L1) {
        if (state == "done"_L1)
            say(m_self.name, text("The compression is measured.", "La compression est mesurée."));
    } else if (state == "done"_L1 && m_store.updating())
        say(m_self.name, text("NihilityOS changed its version.", "NihilityOS a changé de version."));
    else if (state == "done"_L1 && m_store.rebuilding())
        say(m_self.name, text("Your system is rebuilt.", "Ton système est reconstruit."));
    else if (state == "done"_L1 && m_store.switching())
        say(m_self.name, text("Your new bar is ready.", "Ta nouvelle barre est prête."));
    else if (state == "done"_L1 && m_store.sizing())
        say(m_self.name, text("Steam has its new size. Quit it, then open it again.", "Steam a sa nouvelle taille. Quitte-le, puis relance-le."));
    else if (state == "done"_L1 && !m_store.task().isEmpty())
        say(m_self.name, text("The Nix store is clean.", "Le ménage du store Nix est terminé."));
    else if (state == "failed"_L1 && !m_store.task().isEmpty() && !m_store.updating() && !m_store.rebuilding() && !m_store.switching() && !m_store.sizing())
        say(m_self.name, text("The clean-up stopped. Open %1 to know more.", "Le nettoyage s'est arrêté. Ouvre %1 pour en savoir plus.").arg(m_self.name),
            QSystemTrayIcon::Warning);
    else if (state == "done"_L1 && !m_store.skipped().isEmpty())
        say(m_self.name, text("Done, but some updates were left out.", "Terminé, mais des mises à jour ont été laissées de côté."),
            QSystemTrayIcon::Warning);
    else if (state == "done"_L1)
        say(m_self.name, m_store.restoring() ? text("Your configuration is back.", "Ta config est restaurée.") : text("Your applications are ready.", "Tes applications sont prêtes."));
    else if (state == "reboot"_L1)
        say(m_self.name, text("Restart the computer to finish.", "Redémarre l'ordinateur pour terminer."));
    else if (state == "password"_L1 && !m_store.checking())
        say(m_self.name, text("Open %1 to enter your password.", "Ouvre %1 pour entrer ton mot de passe.").arg(m_self.name));
    else if (state == "failed"_L1 && m_store.problem() == "half"_L1)
        say(m_self.name, text("The backup runs, but its files could not be copied.", "La sauvegarde tourne, mais ses fichiers n'ont pas pu être copiés."),
            QSystemTrayIcon::Warning);
    else if (state == "failed"_L1)
        say(m_self.name, text("The change failed, nothing was modified.", "Le changement a échoué, rien n'a été modifié."),
            QSystemTrayIcon::Warning);
    // Leaves the time to read the message.
    if (!m_store.busy())
        QTimer::singleShot(15000, this, &Application::restart);
}
