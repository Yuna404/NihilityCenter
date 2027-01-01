#include "app.h"
#include "iconthemes.h"
#include "keeper.h"
#include "news.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QKeyEvent>
#include <QJsonDocument>
#include <QQuickStyle>
#include <QTextStream>

#include <unistd.h>

using namespace Qt::StringLiterals;

static Setup readSetup(const QCommandLineParser &parser)
{
    QFile file(qEnvironmentVariable("NIHILITY_CENTER_CONFIG", u"/etc/nihility-center/config.json"_s));
    QJsonObject data;
    if (file.open(QIODevice::ReadOnly))
        data = QJsonDocument::fromJson(file.readAll()).object();
    const auto value = [&](const QString &name) {
        return parser.isSet(name) ? parser.value(name) : data[name].toString();
    };
    return { value(u"flake"_s), value(u"host"_s), value(u"file"_s),
        data[u"provided"_s].toVariant().toStringList(), data[u"flathub"_s].toString(),
        data[u"modules"_s].toBool(), data[u"home"_s].toBool(), data[u"caches"_s].toVariant().toStringList(),
        QFileInfo(file).dir().filePath(u"services.json"_s), QFileInfo(file).dir().filePath(u"icons.json"_s),
        QFileInfo(file).dir().filePath(u"sessions"_s), data[u"missing"_s].toVariant().toStringList(),
        data[u"options"_s].toVariant().toStringList(), file.fileName() };
}

// Enter presses the button reached with the keyboard, like Space. Qt only does it on some desktops.
class EnterPresses : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease)
            return false;
        auto *key = static_cast<QKeyEvent *>(event);
        // "waiting" is the box of a shortcut: it takes any key.
        if ((key->key() != Qt::Key_Return && key->key() != Qt::Key_Enter) || (key->modifiers() & ~Qt::KeypadModifier)
            || !object->inherits("QQuickAbstractButton") || !object->property("visualFocus").toBool() || object->property("waiting").toBool())
            return false;
        QKeyEvent space(event->type(), Qt::Key_Space, Qt::NoModifier, u" "_s, key->isAutoRepeat());
        QCoreApplication::sendEvent(object, &space);
        return true;
    }
};

int main(int argc, char *argv[])
{
    // Without a window, so without the weight of one.
    if (argc > 1 && qstrcmp(argv[1], "--news") == 0)
        return News::run(argc, argv);
    if (argc > 1 && qstrcmp(argv[1], "--keep-files") == 0) {
        QCoreApplication app(argc, argv);
        return Keeper::run();
    }
    if (argc > 1 && qstrcmp(argv[1], "--paint-folders") == 0) {
        QCoreApplication app(argc, argv);
        return IconThemes::follow().isEmpty() ? 0 : 1;
    }

    // The animations follow a real clock, so they last the same time on every screen.
    if (!qEnvironmentVariableIsSet("QSG_USE_SIMPLE_ANIMATION_DRIVER"))
        qputenv("QSG_USE_SIMPLE_ANIMATION_DRIVER", "1");

    // The file windows are the ones of the desktop (xdg-desktop-portal). Without a portal, Qt shows its own.
    // A theme chosen in the session decides by itself. What this program starts does not inherit it.
    const bool themed = !qEnvironmentVariableIsEmpty("QT_QPA_PLATFORMTHEME");
    if (!themed)
        qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");
    QApplication app(argc, argv);
    if (!themed)
        qunsetenv("QT_QPA_PLATFORMTHEME");
    app.setQuitOnLastWindowClosed(false);
    // The same for the whole family: it is the name of the shared folders.
    app.setApplicationName(Suite::center);
    app.setApplicationVersion(QStringLiteral(NIHILITY_CENTER_VERSION));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOptions({
        { u"flake"_s, u"Folder of the NixOS configuration."_s, u"folder"_s },
        { u"host"_s, u"Name of the configuration in the flake."_s, u"name"_s },
        { u"file"_s, u"List of applications to edit."_s, u"file"_s },
        { u"open"_s, u"Open the window on this page."_s, u"page"_s },
        { u"first"_s, u"With nihility-hello: do nothing when this person already saw it."_s },
        { u"hidden"_s, u"Start in the tray, without a window."_s },
        { u"news"_s, u"Say on the desktop that NihilityOS has an update, and quit. Only as the first option."_s },
        { u"paint-folders"_s, u"Give the folders the colors of the wallpaper again, and quit. Noctalia calls it. Only as the first option."_s },
        { u"keep-files"_s, u"Keep a copy of the files that changed, when the person asked for it, and quit. Only as the first option."_s },
        { u"search"_s, u"Print the results of a search and quit."_s, u"text"_s },
        { u"setup"_s, u"Print the lines that the first start would add to a configuration, and quit."_s, u"folder"_s },
        { u"matches"_s, u"Print the applications found in both nixpkgs and Flathub, and quit."_s },
    });
    parser.process(app);

    const Setup setup = readSetup(parser);
    if (parser.isSet(u"search"_s) || parser.isSet(u"matches"_s)) {
        Channels channels(setup.flake);
        channels.check();
        Catalog catalog(setup.flake, setup.flathubReady(), &channels);
        QObject::connect(&catalog, &Catalog::changed, &app, [&] {
            QTextStream out(stdout);
            if (!catalog.error().isEmpty()) {
                QTextStream(stderr) << "nihility-center: " << catalog.error() << '\n';
                app.exit(1);
            } else if (catalog.nixReady() && catalog.flathubReady()) {
                if (parser.isSet(u"matches"_s))
                    out << catalog.dumpMatches();
                for (const QVariant &item : catalog.search(parser.value(u"search"_s), 15)) {
                    const QVariantMap map = item.toMap();
                    out << map[u"name"_s].toString() << '\t' << map[u"attribute"_s].toString() << '\t'
                        << map[u"flatpak"_s].toString() << '\t' << map[u"summary"_s].toString() << '\n';
                }
                app.exit(0);
            }
        });
        catalog.load();
        return app.exec();
    }

    if (parser.isSet(u"setup"_s)) {
        Store store({});
        Wizard wizard(&store, true);
        QObject::connect(&wizard, &Wizard::changed, &app, [&] {
            if (wizard.busy())
                return;
            if (parser.isSet(u"host"_s) && wizard.host() != parser.value(u"host"_s) && wizard.hosts().contains(parser.value(u"host"_s))) {
                wizard.chooseHost(parser.value(u"host"_s));
                return;
            }
            if (wizard.problem().isEmpty() && wizard.preview().isEmpty() && wizard.hosts().isEmpty())
                return;
            if (wizard.problem().isEmpty() && wizard.host().isEmpty()) {
                QTextStream(stderr) << "nihility-center: choose a computer with --host: " << wizard.hosts().join(u' ') << '\n';
                ::_exit(1);
            }
            QTextStream out(stdout);
            if (!wizard.problem().isEmpty())
                out << wizard.problem() << ' ' << wizard.message() << '\n';
            for (const QVariant &file : wizard.preview()) {
                out << "# " << file.toMap()[u"name"_s].toString() << '\n';
                for (const QVariant &row : file.toMap()[u"rows"_s].toList()) {
                    const QString kind = row.toMap()[u"kind"_s].toString();
                    out << (kind == "add"_L1 ? "+ " : kind == "remove"_L1 ? "- " : "  ") << row.toMap()[u"text"_s].toString() << '\n';
                }
            }
            out.flush();
            ::_exit(wizard.problem().isEmpty() ? 0 : 1);
        });
        wizard.choose(parser.value(u"setup"_s));
        return app.exec();
    }

    QQuickStyle::setStyle(u"Basic"_s);
    // The first start is in Nihility Center, whatever was opened.
    const Member self = Suite::find(setup.valid() || !setup.flake.isEmpty() ? QFileInfo(QString::fromLocal8Bit(argv[0])).fileName() : Suite::center);
    if (parser.isSet(u"first"_s) && (self.id != Suite::hello || Application::greeted()))
        return 0;
    app.setApplicationDisplayName(self.name);
    app.setDesktopFileName(self.id);
    app.setWindowIcon(QIcon(Application::logo(self.id)));
    app.installEventFilter(new EnterPresses(&app));
    Application application(setup, self);
    if (!application.start(parser.isSet(u"hidden"_s), parser.value(u"open"_s)))
        return 0;
    return app.exec();
}
