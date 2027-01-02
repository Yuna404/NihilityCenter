#include "news.h"

#include "updates.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QVariantMap>

#include <utility>

using namespace Qt::StringLiterals;

namespace {

QString settingsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/nihility-center/settings.ini"_s;
}

QString toldFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/nihility-center/told.ini"_s;
}

} // namespace

// ---- Message ---- //

bool Message::show(const QString &app, const QString &icon, const QString &title, const QString &text, const QString &see, const QString &mute)
{
    const QString service = u"org.freedesktop.Notifications"_s;
    const QString path = u"/org/freedesktop/Notifications"_s;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!m_listens) {
        m_listens = true;
        bus.connect(service, path, service, u"ActivationToken"_s, this, SLOT(allow(uint, QString)));
        bus.connect(service, path, service, u"ActionInvoked"_s, this, SLOT(press(uint, QString)));
        bus.connect(service, path, service, u"NotificationClosed"_s, this, SLOT(end(uint, uint)));
    }
    QDBusMessage call = QDBusMessage::createMethodCall(service, path, service, u"Notify"_s);
    // The new one takes the place of the one before.
    call << app << m_id << icon << title << text << QStringList { u"default"_s, see, u"mute"_s, mute } << QVariantMap {} << -1;
    const QDBusReply<uint> reply = bus.call(call, QDBus::Block, 3000);
    m_id = reply.isValid() ? reply.value() : 0;
    return reply.isValid();
}

void Message::allow(uint message, const QString &token)
{
    if (message == m_id)
        m_token = token;
}

void Message::press(uint message, const QString &action)
{
    if (message != m_id)
        return;
    if (action == "mute"_L1)
        emit muted();
    else
        emit clicked(std::exchange(m_token, {}));
}

// 1: it left the screen by itself, but it can still be in the list of the desktop.
void Message::end(uint message, uint reason)
{
    if (message == m_id && reason != 1)
        emit closed();
}

// ---- NihilityOS ---- //

bool News::known(const QString &version)
{
    return QSettings(toldFile(), QSettings::IniFormat).value("system").toString() == version;
}

void News::remember(const QString &version)
{
    if (!version.isEmpty() && !known(version))
        QSettings(toldFile(), QSettings::IniFormat).setValue("system", version);
}

int News::run(int &argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QFile file(qEnvironmentVariable("NIHILITY_CENTER_CONFIG", u"/etc/nihility-center/config.json"_s));
    if (!QSettings(settingsFile(), QSettings::IniFormat).value("announce", true).toBool() || !file.open(QIODevice::ReadOnly))
        return 0;
    Updates updates(QJsonDocument::fromJson(file.readAll())["flake"_L1].toString());
    if (!updates.available())
        return 0;
    const QString language = QSettings(settingsFile(), QSettings::IniFormat).value("language").toString();
    const bool french = language.isEmpty() ? QLocale::system().language() == QLocale::French : language == "fr"_L1;
    const auto text = [french](const char *english, const char *other) { return QString::fromUtf8(french ? other : english); };
    Message message;
    QObject::connect(&message, &Message::closed, &app, &QCoreApplication::quit);
    QObject::connect(&message, &Message::muted, &app, [] {
        QSettings(settingsFile(), QSettings::IniFormat).setValue("announce", false);
        QCoreApplication::quit();
    });
    QObject::connect(&message, &Message::clicked, &app, [](const QString &token) {
        // Outside of this service: the window stays when it ends. The session gives it the screen.
        QStringList start { u"--user"_s, u"--collect"_s, u"--quiet"_s, u"--setenv=PATH="_s + qEnvironmentVariable("PATH") };
        if (!token.isEmpty())
            start << u"--setenv=XDG_ACTIVATION_TOKEN="_s + token;
        QProcess::execute(u"systemd-run"_s, start << u"nihility-center"_s << u"--open"_s << u"updates"_s);
        QCoreApplication::quit();
    });
    QObject::connect(&updates, &Updates::changed, &app, [&] {
        if (updates.state() == "checking"_L1)
            return;
        // Without internet or without a desktop that shows messages, the next look tries again.
        if (updates.state() != "ready"_L1 || !updates.fresh() || known(updates.version())
            || !message.show(u"Nihility Center"_s, u"nihility-center"_s, text("There is an update of NihilityOS", "Il y a une mise à jour de NihilityOS"),
                text("Click to see what is new.", "Clique pour voir les nouveautés."), text("See", "Voir"), text("Do not tell me anymore", "Ne plus me prévenir"))) {
            app.quit();
            return;
        }
        remember(updates.version());
        QTimer::singleShot(std::chrono::minutes(10), &app, &QCoreApplication::quit);
    });
    updates.check();
    return app.exec();
}
