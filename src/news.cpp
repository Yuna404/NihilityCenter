#include "news.h"

#include "updates.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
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

using namespace Qt::StringLiterals;

namespace {

const QString service = u"org.freedesktop.Notifications"_s;
const QString path = u"/org/freedesktop/Notifications"_s;

QString settingsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/nihility-center/settings.ini"_s;
}

QString toldFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/nihility-center/told.ini"_s;
}

// Follows the buttons of one message.
class Answer : public QObject {
    Q_OBJECT

public:
    uint id = 0;

public slots:
    void pressed(uint message, const QString &action)
    {
        if (message != id)
            return;
        if (action == "mute"_L1)
            QSettings(settingsFile(), QSettings::IniFormat).setValue("announce", false);
        else
            // Outside of this service: the window stays when it ends. The session gives it the screen.
            QProcess::execute(u"systemd-run"_s, { u"--user"_s, u"--collect"_s, u"--quiet"_s, u"--setenv=PATH="_s + qEnvironmentVariable("PATH"), u"nihility-center"_s, u"--open"_s, u"updates"_s });
        QCoreApplication::quit();
    }
    // 1: it left the screen by itself, but it can still be in the list of the desktop.
    void closed(uint message, uint reason)
    {
        if (message == id && reason != 1)
            QCoreApplication::quit();
    }
};

bool show(Answer *answer)
{
    const QString language = QSettings(settingsFile(), QSettings::IniFormat).value("language").toString();
    const bool french = language.isEmpty() ? QLocale::system().language() == QLocale::French : language == "fr"_L1;
    const auto text = [french](const char *english, const char *other) { return QString::fromUtf8(french ? other : english); };
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(service, path, service, u"ActionInvoked"_s, answer, SLOT(pressed(uint, QString)));
    bus.connect(service, path, service, u"NotificationClosed"_s, answer, SLOT(closed(uint, uint)));
    QDBusInterface desktop(service, path, service, bus);
    const QDBusReply<uint> reply = desktop.call(u"Notify"_s, u"Nihility Center"_s, 0u, u"nihility-center"_s, text("NihilityOS has an update", "Mise à jour de NihilityOS dispo"),
        text("Click to see what is new.", "Clique pour voir les nouveautés."),
        QStringList { u"default"_s, text("See", "Voir"), u"mute"_s, text("Do not tell me anymore", "Ne plus me prévenir") },
        QVariantMap { { u"desktop-entry"_s, u"nihility-center"_s } }, -1);
    answer->id = reply.isValid() ? reply.value() : 0;
    return reply.isValid();
}

} // namespace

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
    Answer answer;
    QObject::connect(&updates, &Updates::changed, &app, [&] {
        if (updates.state() == "checking"_L1)
            return;
        // Without internet or without a desktop that shows messages, the next look tries again.
        if (updates.state() != "ready"_L1 || !updates.fresh() || known(updates.version()) || !show(&answer)) {
            app.quit();
            return;
        }
        remember(updates.version());
        QTimer::singleShot(std::chrono::minutes(10), &app, &QCoreApplication::quit);
    });
    updates.check();
    return app.exec();
}

#include "news.moc"
