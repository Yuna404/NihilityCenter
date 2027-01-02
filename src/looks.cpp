#include "looks.h"

#include "configtext.h"
#include "iconthemes.h"
#include "icons.h"

#include <QBuffer>
#include <QColorSpace>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QStandardPaths>
#include <QThread>
#include <QtConcurrent>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {

constexpr int format = 1;
constexpr qint64 largestFile = 60 * 1024 * 1024;
constexpr int largestSide = 5120;
// How DMS makes its colors, beside the name of its theme.
const QStringList tuning { u"matugenScheme"_s, u"matugenSpec"_s, u"matugenSourceMode"_s, u"matugenSurfaceTint"_s, u"matugenSeedColor"_s, u"matugenContrast"_s };

QString configFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
}

QJsonObject readObject(const QString &path)
{
    return QJsonDocument::fromJson(ConfigText::readText(path).toUtf8()).object();
}

bool matches(const QString &text, const char *pattern)
{
    return QRegularExpression(QRegularExpression::anchoredPattern(QString::fromUtf8(pattern)), QRegularExpression::UseUnicodePropertiesOption).match(text).hasMatch();
}

// The name of a theme or of a palette: it can never be a path nor an option.
QString named(const QJsonValue &value)
{
    const QString text = value.toString().trimmed();
    return matches(text, "[\\p{L}\\p{N}][\\p{L}\\p{N}\\p{M} ._+()-]{0,59}") ? text : QString();
}

// The simple values: a number, yes or no, a color, a word.
QJsonValue plain(const QJsonValue &value)
{
    if (value.isBool() || (value.isDouble() && std::isfinite(value.toDouble()) && std::abs(value.toDouble()) < 1e6))
        return value;
    return value.isString() && matches(value.toString(), "[\\p{L}\\p{N}#][\\p{L}\\p{N}\\p{M} .,:_+()-]{0,79}|") ? value : QJsonValue(QJsonValue::Undefined);
}

QJsonObject palette(const QJsonObject &from, int depth = 0)
{
    QJsonObject kept;
    for (auto it = from.begin(); it != from.end() && kept.size() < 120; ++it) {
        if (!matches(it.key(), "\\w[\\w-]{0,39}"))
            continue;
        if (it->isObject()) {
            if (depth < 5)
                kept[it.key()] = palette(it->toObject(), depth + 1);
        } else if (it->isArray()) { // the variants of a theme of DMS
            QJsonArray list;
            for (const QJsonValue &one : it->toArray())
                if (list.size() < 40 && one.isObject() && depth < 5)
                    list << palette(one.toObject(), depth + 1);
            kept[it.key()] = list;
        } else if (const QJsonValue value = plain(*it); !value.isUndefined())
            kept[it.key()] = value;
    }
    return kept;
}

// ---- Shells ---- //

// What the command writes, or nothing when it fails.
QString ask(const QString &program, const QStringList &arguments, bool *good = nullptr)
{
    QProcess process;
    process.start(program, arguments);
    const bool done = process.waitForFinished(8000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    const QString text = done ? QString::fromUtf8(process.readAllStandardOutput()).trimmed() : QString();
    const bool fine = done && !text.startsWith("error"_L1, Qt::CaseInsensitive);
    if (good)
        *good = fine;
    return fine ? text : QString();
}

QString dms(const QStringList &words, bool *good = nullptr) { return ask(u"dms"_s, QStringList { u"ipc"_s, u"call"_s } + words, good); }
QString noctalia(const QStringList &words, bool *good = nullptr) { return ask(u"noctalia"_s, QStringList { u"msg"_s } + words, good); }

// It answers in JSON.
QJsonValue getDms(const QString &key) { return QJsonDocument::fromJson('[' + dms({ u"settings"_s, u"get"_s, key }).toUtf8() + ']').array().at(0); }

bool setDms(const QString &key, const QString &value) { return dms({ u"settings"_s, u"set"_s, key, value }) == "SETTINGS_SET_SUCCESS"_L1; }

QString textOf(const QJsonValue &value)
{
    return value.isBool() ? (value.toBool() ? u"true"_s : u"false"_s) : value.isDouble() ? QString::number(value.toDouble()) : value.toString();
}

QStringList outputs()
{
    QStringList names;
    for (const QScreen *screen : QGuiApplication::screens())
        names << screen->name();
    return names;
}

// The two shells do not make the same colors from a picture, but some of their recipes have the same name.
QString recipe(const QString &shell, const QString &other)
{
    QString name = other;
    name.remove(u"scheme-"_s).remove(u"m3-"_s);
    const bool shared = QStringList { u"tonal-spot"_s, u"content"_s, u"fruit-salad"_s, u"rainbow"_s, u"monochrome"_s }.contains(name);
    return shell == "dms"_L1 ? u"scheme-"_s + (shared ? name : u"tonal-spot"_s) : u"m3-"_s + (shared ? name : u"content"_s);
}

QString pictureOf(const QString &id)
{
    const QStringList files = QDir(Looks::folder() + u'/' + id).entryList({ u"wallpaper.*"_s }, QDir::Files);
    return files.isEmpty() ? QString() : Looks::folder() + u'/' + id + u'/' + files.first();
}

const QString before = u"/before.json"_s; // what was there before the last look. It never leaves this computer.

bool known(const QString &id) { return matches(id, "[a-z0-9][a-z0-9-]{0,60}"); }

QString newId(const QString &name)
{
    QString word = name.toLower().normalized(QString::NormalizationForm_D);
    static const QRegularExpression other(u"[^a-z0-9]+"_s);
    word = word.replace(other, u"-"_s).left(30);
    while (word.startsWith(u'-'))
        word.removeFirst();
    // Never twice the same: the shells keep the pictures in mind by their address.
    return (word.isEmpty() ? u"look"_s : word) + u'-' + QString::number(QDateTime::currentMSecsSinceEpoch(), 36);
}

bool store(const QString &id, const QJsonObject &look)
{
    return QDir().mkpath(Looks::folder() + u'/' + id) && ConfigText::writeText(Looks::folder() + u'/' + id + u"/look.json"_s, QString::fromUtf8(QJsonDocument(look).toJson()));
}

// The pictures of the looks that are gone, except the ones that are still on the desktop.
void sweep(const QStringList &used)
{
    const QString old = ConfigText::readText(Looks::folder() + before);
    for (const QString &id : QDir(Looks::folder()).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString place = Looks::folder() + u'/' + id + u'/';
        const bool needed = QFileInfo::exists(place + u"look.json"_s) || old.contains(place) || std::any_of(used.begin(), used.end(), [&](const QString &path) { return path.startsWith(place); });
        if (known(id) && !needed)
            QDir(place).removeRecursively();
    }
}

} // namespace

Looks::Looks(const QString &shell, const Desk &desk, QObject *parent)
    : QObject(parent)
    , m_shell(shell)
    , m_desk(desk)
{
}

QString Looks::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/nihility-center/looks"_s;
}

bool Looks::canReturn() const { return QFileInfo::exists(folder() + before); }

QString Looks::fileName(const QString &name)
{
    static const QRegularExpression other(u"[^\\w .-]+"_s, QRegularExpression::UseUnicodePropertiesOption);
    const QString word = QString(name).remove(other).trimmed();
    return (word.isEmpty() || word.startsWith(u'.') ? u"look"_s : word) + u".nihility-look"_s;
}

// ---- What a look holds ---- //

QJsonObject Looks::clean(const QJsonObject &look)
{
    QJsonObject kept { { u"format"_s, format } };
    QString name;
    for (const QChar letter : look["name"_L1].toString().simplified().left(60))
        if (letter.isPrint())
            name += letter;
    kept["name"_L1] = name.isEmpty() ? u"Look"_s : name;
    for (const auto key : { "shell"_L1, "compositor"_L1 })
        if (const QString value = look[key].toString(); matches(value, "[A-Za-z]{1,20}"))
            kept[key] = value;
    kept["received"_L1] = look["received"_L1].toBool();
    if (look["light"_L1].isBool())
        kept["light"_L1] = look["light"_L1];

    QJsonArray dots;
    for (const QJsonValue &dot : look["dots"_L1].toArray())
        if (dots.size() < 5 && matches(dot.toString(), "#[0-9A-Fa-f]{6}"))
            dots << dot;
    kept["dots"_L1] = dots;

    const QJsonObject colors = look["colors"_L1].toObject();
    QJsonObject colorsKept;
    if (const QString source = colors["source"_L1].toString(); QStringList { u"wallpaper"_s, u"builtin"_s, u"community"_s, u"custom"_s }.contains(source))
        colorsKept["source"_L1] = source;
    if (const QString value = named(colors["name"_L1]); !value.isEmpty())
        colorsKept["name"_L1] = value;
    if (colors["palette"_L1].isObject())
        colorsKept["palette"_L1] = palette(colors["palette"_L1].toObject());
    QJsonObject tuned;
    for (const QString &key : tuning)
        if (const QJsonValue value = plain(colors["tuning"_L1][key]); !value.isUndefined())
            tuned[key] = value;
    if (!tuned.isEmpty())
        colorsKept["tuning"_L1] = tuned;
    if (!colorsKept.isEmpty())
        kept["colors"_L1] = colorsKept;

    if (const QString theme = named(look["icons"_L1]["theme"_L1]); !theme.isEmpty())
        kept["icons"_L1] = QJsonObject { { u"theme"_s, theme }, { u"painted"_s, look["icons"_L1]["painted"_L1].toBool() } };

    QJsonObject settings;
    const QJsonObject given = look["settings"_L1].toObject();
    for (auto it = given.begin(); it != given.end() && settings.size() < 200; ++it)
        if (const QJsonValue value = plain(*it); !value.isUndefined() && matches(it.key(), "[A-Za-z][A-Za-z-]{0,39}"))
            settings[it.key()] = value;
    kept["settings"_L1] = settings;
    return kept;
}

QByteArray Looks::bare(const QByteArray &picture)
{
    QBuffer buffer;
    buffer.setData(picture);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true); // a photo that was taken with the phone on its side
    const QSize size = reader.size();
    if (!QList<QByteArray> { "png", "jpeg", "jpg", "webp", "bmp", "gif" }.contains(reader.format()) || size.width() > 20000 || size.height() > 20000)
        return {};
    if (std::max(size.width(), size.height()) > largestSide)
        reader.setScaledSize(size.scaled(largestSide, largestSide, Qt::KeepAspectRatio));
    QImage image = reader.read();
    if (image.isNull())
        return {};
    if (image.colorSpace().isValid())
        image.convertToColorSpace(QColorSpace::SRgb);
    // Drawn on a new one, that never had any text.
    QImage drawn(image.size(), QImage::Format_RGB32);
    drawn.fill(Qt::black);
    QPainter painter(&drawn);
    painter.drawImage(0, 0, image);
    painter.end();
    QByteArray bytes;
    QBuffer out(&bytes);
    out.open(QIODevice::WriteOnly);
    return drawn.save(&out, "JPG", 90) ? bytes : QByteArray();
}

// Everything of the shell. The names that begin with "_" are only for this computer, see goBack().
QJsonObject Looks::capture(const QString &shell, bool *good)
{
    QJsonObject look { { u"shell"_s, shell } };
    QJsonObject colors;
    QJsonObject walls; // screen, picture
    QString theme = IconThemes::family(IconThemes::inUse());
    bool painted = shell == "noctalia"_L1 && IconThemes::painted(shell);
    *good = true;
    if (shell == "dms"_L1) {
        const QJsonObject settings = QJsonDocument::fromJson(dms({ u"settings"_s, u"dump"_s }).toUtf8()).object();
        const QJsonObject session = QJsonDocument::fromJson(dms({ u"settings"_s, u"dumpSession"_s }).toUtf8()).object();
        if (settings.isEmpty() || session.isEmpty()) {
            *good = false;
            return {};
        }
        // The dump leaves out what still has the value DMS comes with.
        const auto value = [&settings](const QString &key) { return settings.contains(key) ? settings[key] : getDms(key); };
        look["light"_L1] = session["isLightMode"_L1].toBool();
        const QString name = value(u"currentThemeName"_s).toString();
        const QString category = value(u"currentThemeCategory"_s).toString();
        const QString file = settings["customThemeFile"_L1].toString();
        const bool custom = name == "custom"_L1 || category == "registry"_L1;
        colors["source"_L1] = name == "dynamic"_L1 ? u"wallpaper"_s : custom ? u"custom"_s : u"builtin"_s;
        colors["name"_L1] = custom ? QFileInfo(file).completeBaseName() : name;
        if (custom)
            colors["palette"_L1] = readObject(ConfigText::included(file, {}));
        QJsonObject tuned;
        for (const QString &key : tuning)
            tuned[key] = value(key);
        colors["tuning"_L1] = tuned;
        colors["_category"_L1] = category;
        colors["_name"_L1] = name;
        colors["_file"_L1] = file;
        if (const QString icons = value(u"iconThemeDark"_s).toString(); !icons.isEmpty())
            theme = IconThemes::family(icons);
        painted = settings["iconFolderRecolor"_L1].toBool();
        walls[u"*"_s] = session["wallpaperPath"_L1];
        if (session["perMonitorWallpaper"_L1].toBool())
            for (const QString &screen : outputs())
                if (const QString path = dms({ u"wallpaper"_s, u"getFor"_s, screen }); !path.isEmpty())
                    walls[screen] = path;
        // The picture of the other half of the day: a look of that mode takes its place.
        if (session["perModeWallpaper"_L1].toBool())
            look["_otherMode"_L1] = session[session["isLightMode"_L1].toBool() ? "wallpaperPathDark"_L1 : "wallpaperPathLight"_L1];
    } else if (shell == "noctalia"_L1) {
        const QStringList scheme = noctalia({ u"color-scheme-get"_s }, good).split(u' ');
        if (!*good)
            return {};
        const QString mode = noctalia({ u"theme-mode-get"_s });
        look["light"_L1] = mode == "light"_L1;
        look["_mode"_L1] = noctalia({ u"config-get"_s, u"theme.mode"_s }).remove(u'\'').remove(u'"');
        const QString name = scheme.sliced(1).join(u' ');
        colors["source"_L1] = scheme[0];
        colors["name"_L1] = name;
        if (scheme[0] == "custom"_L1)
            colors["palette"_L1] = readObject(configFolder() + u"/noctalia/palettes/"_s + name + u".json"_s);
        walls[u"*"_s] = noctalia({ u"wallpaper-get"_s });
        for (const QString &screen : outputs())
            if (const QString path = noctalia({ u"wallpaper-get"_s, screen }); !path.isEmpty() && path != walls["*"_L1].toString())
                walls[screen] = path;
    }
    for (auto it = walls.begin(); it != walls.end(); ++it)
        if (const QString path = it->toString(); path.startsWith(u'~') || path.startsWith(u'$'))
            *it = ConfigText::included(path, {});
    look["colors"_L1] = colors;
    look["icons"_L1] = QJsonObject { { u"theme"_s, theme }, { u"painted"_s, painted } };
    look["_walls"_L1] = walls;
    return look;
}

// Gives what could not be used.
QStringList Looks::wear(const QString &shell, const QJsonObject &look, const QString &id)
{
    QStringList missed;
    const bool isDms = shell == "dms"_L1;
    const QJsonObject colors = look["colors"_L1].toObject();
    const QJsonObject walls = look["_walls"_L1].toObject(); // only when going back
    const bool light = look["light"_L1].toBool();
    const auto turnDms = [](const QString &mode) {
        if (dms({ u"theme"_s, u"getMode"_s }) == mode)
            return;
        dms({ u"theme"_s, mode });
        for (int i = 0; i < 20 && dms({ u"theme"_s, u"getMode"_s }) != mode; ++i)
            QThread::msleep(100);
    };
    if (shell == "dms"_L1 || shell == "noctalia"_L1) {
        bool otherLost = false;
        // The mode first: some people have a picture for the day and one for the night.
        if (look.contains("light"_L1)) {
            const QString mode = light ? u"light"_s : u"dark"_s;
            const QString kept = look["_mode"_L1].toString();
            if (!isDms)
                noctalia({ u"theme-mode-set"_s, kept.isEmpty() ? mode : kept });
            else {
                // DMS only changes the picture of the mode it is in.
                const QString other = look["_otherMode"_L1].toString();
                const QJsonObject session = QJsonDocument::fromJson(dms({ u"settings"_s, u"dumpSession"_s }).toUtf8()).object();
                if (!other.isEmpty() && session["perMonitorWallpaper"_L1].toBool()) {
                    otherLost = true; // one for each screen and each mode: DMS cannot be told
                } else if (QFileInfo::exists(other) && session["perModeWallpaper"_L1].toBool() && session[light ? "wallpaperPathDark"_L1 : "wallpaperPathLight"_L1].toString() != other) {
                    turnDms(light ? u"dark"_s : u"light"_s);
                    dms({ u"wallpaper"_s, u"set"_s, other });
                }
                turnDms(mode);
            }
        }

        // The picture before the colors that are made from it.
        const auto show = [&](const QString &screen, const QString &path) {
            bool good = false;
            if (isDms)
                good = dms(screen.isEmpty() ? QStringList { u"wallpaper"_s, u"set"_s, path } : QStringList { u"wallpaper"_s, u"setFor"_s, screen, path }).startsWith("SUCCESS"_L1);
            else
                noctalia(screen.isEmpty() ? QStringList { u"wallpaper-set"_s, path } : QStringList { u"wallpaper-set"_s, screen, path }, &good);
            return good;
        };
        const QString picture = walls.isEmpty() ? pictureOf(id) : walls["*"_L1].toString();
        const bool wanted = !walls.isEmpty() || !picture.isEmpty();
        // A plain color: Noctalia takes it back, DMS has no command for it.
        const auto usable = [isDms](const QString &path) { return !path.isEmpty() && (QFileInfo::exists(path) || (!isDms && path.startsWith("color:"_L1))); };
        const bool there = usable(picture);
        const bool apart = isDms && QJsonDocument::fromJson(dms({ u"settings"_s, u"dumpSession"_s }).toUtf8())["perMonitorWallpaper"_L1].toBool(); // one for each screen
        bool shown = there;
        if (there && !apart)
            shown = show({}, picture);
        if (wanted)
            for (const QString &screen : outputs())
                if (const QString own = walls[screen].toString(); usable(own) || (there && apart))
                    shown = show(screen, usable(own) ? own : picture) || shown;
        if (otherLost || (!picture.isEmpty() && !shown))
            missed << u"wallpaper"_s;

        const bool same = look["shell"_L1].toString() == shell;
        const QString source = colors["source"_L1].toString();
        const QJsonObject own = colors["palette"_L1].toObject();
        const QJsonObject tuned = colors["tuning"_L1].toObject();
        bool painted = true;
        const auto pickDms = [](const QString &category, const QString &name, const QString &file) {
            // The same name again would not read the new file.
            const QString now = getDms(u"currentThemeName"_s).toString();
            if (name == "custom"_L1 && now == name && getDms(u"customThemeFile"_s).toString() != file)
                setDms(u"currentThemeName"_s, u"dynamic"_s);
            // A look of an older version did not write the colors that DMS comes with.
            return (name != "custom"_L1 || setDms(u"customThemeFile"_s, file)) && setDms(u"currentThemeCategory"_s, category.isEmpty() ? u"generic"_s : category) && setDms(u"currentThemeName"_s, name.isEmpty() ? u"purple"_s : name);
        };
        if (!same && source != "wallpaper"_L1)
            missed << u"colors"_s; // its palettes do not exist here: the colors of the picture
        if (source.isEmpty())
            painted = true;
        else if (isDms) {
            if (same)
                for (auto it = tuned.begin(); it != tuned.end(); ++it)
                    if (const QString value = textOf(*it); textOf(getDms(it.key())) != value)
                        setDms(it.key(), value);
            if (colors.contains("_name"_L1))
                painted = pickDms(colors["_category"_L1].toString(), colors["_name"_L1].toString(), colors["_file"_L1].toString());
            else if (same && source == "builtin"_L1)
                painted = pickDms(u"generic"_s, colors["name"_L1].toString(), {});
            else if (same && source == "custom"_L1 && !own.isEmpty()) {
                const QString file = folder() + u'/' + id + u"/palette.json"_s;
                painted = ConfigText::writeText(file, QString::fromUtf8(QJsonDocument(own).toJson())) && pickDms(u"custom"_s, u"custom"_s, file);
            } else
                painted = (same || setDms(u"matugenScheme"_s, recipe(shell, colors["name"_L1].toString()))) && pickDms(u"dynamic"_s, u"dynamic"_s, {});
        } else {
            QString name = colors["name"_L1].toString();
            const auto pick = [](const QString &from, const QString &what) { bool good = false; noctalia({ u"color-scheme-set"_s, from, what }, &good); return good; };
            if (!same)
                painted = pick(u"wallpaper"_s, recipe(shell, tuned["matugenScheme"_L1].toString()));
            else if (source == "custom"_L1 && !own.isEmpty()) {
                // The palette of the person stays as it is, even with the same name.
                const QString place = configFolder() + u"/noctalia/palettes/"_s;
                if (palette(readObject(place + name + u".json"_s)) != palette(own)) {
                    name = u"look-"_s + id;
                    painted = QDir().mkpath(place) && ConfigText::writeText(place + name + u".json"_s, QString::fromUtf8(QJsonDocument(own).toJson()));
                }
                painted = painted && pick(source, name);
            } else
                painted = pick(source, name);
        }
        if (!painted && !missed.contains(u"colors"_s))
            missed << u"colors"_s;
    } else
        missed << u"wallpaper"_s << u"colors"_s;

    if (const QString theme = look["icons"_L1]["theme"_L1].toString(); !theme.isEmpty()) {
        const bool paint = look["icons"_L1]["painted"_L1].toBool();
        if (!shell.isEmpty() && !IconThemes::setPainted(shell, paint).isEmpty() && paint && !missed.contains(u"colors"_s))
            missed << u"colors"_s;
        // A theme already in use needs nothing, even when its folder is not found.
        if (!IconThemes::use(shell, theme, !light).isEmpty() && IconThemes::family(IconThemes::inUse()) != theme)
            missed << u"icons"_s;
    }
    return missed;
}

// ---- List ---- //

void Looks::refresh()
{
    m_looks.clear();
    const QStringList icons = IconThemes::installed(IconThemes::folders());
    const QStringList pointers = PointerImages::themes();
    const QDir place(folder());
    QList<std::pair<qint64, QVariantMap>> list;
    for (const QString &id : place.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QFileInfo file(place.filePath(id + u"/look.json"_s));
        if (!known(id) || !file.exists())
            continue;
        const QJsonObject look = clean(readObject(file.filePath()));
        const QString picture = pictureOf(id);
        const QString theme = look["icons"_L1]["theme"_L1].toString();
        const QString pointer = look["settings"_L1]["cursorTheme"_L1].toString();
        const QJsonObject colors = look["colors"_L1].toObject();
        list << std::make_pair(file.lastModified().toMSecsSinceEpoch(), QVariantMap { { u"id"_s, id }, { u"name"_s, look["name"_L1].toString() }, { u"received"_s, look["received"_L1].toBool() },
            { u"picture"_s, picture.isEmpty() ? QString() : QUrl::fromLocalFile(picture).toString(QUrl::FullyEncoded) }, { u"dots"_s, look["dots"_L1].toArray().toVariantList() },
            { u"shell"_s, look["shell"_L1].toString() }, { u"sameShell"_s, look["shell"_L1].toString() == m_shell }, { u"wallColors"_s, colors["source"_L1].toString() == "wallpaper"_L1 },
            { u"compositor"_s, look["compositor"_L1].toString() }, { u"icons"_s, theme }, { u"iconsHere"_s, theme.isEmpty() || icons.contains(theme) || (m_shell == "dms"_L1 && IconThemes::ofDms(theme)) },
            { u"pointer"_s, pointer }, { u"pointerHere"_s, pointer.isEmpty() || pointer == "default"_L1 || pointers.contains(pointer) } });
    }
    std::sort(list.begin(), list.end(), [](const auto &one, const auto &other) { return one.first > other.first; });
    for (const auto &[date, look] : std::as_const(list))
        m_looks << look;
    if (m_current.isEmpty())
        m_current = readObject(folder() + before)["now"_L1].toString();
    emit changed();
}

void Looks::run(const QString &what, const std::function<Result()> &work, const std::function<void(const Result &)> &done)
{
    m_busy = what;
    m_problem.clear();
    m_missed.clear();
    m_sent.clear();
    emit changed();
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, done] {
        watcher->deleteLater();
        const Result result = watcher->result();
        m_busy.clear();
        m_problem = result.problem;
        m_missed = result.missed;
        done(result);
        refresh();
    });
    watcher->setFuture(QtConcurrent::run(work));
}

void Looks::save(const QString &name, const QStringList &dots)
{
    if (!m_busy.isEmpty())
        return;
    const QJsonObject settings = QJsonObject::fromVariantMap(m_desk.read());
    run(u"save"_s, [=, shell = m_shell, compositor = m_desk.name]() -> Result {
        bool good = false;
        QJsonObject look = capture(shell, &good);
        if (!good)
            return { u"shell"_s, {}, {} };
        const QJsonObject walls = look["_walls"_L1].toObject();
        look["name"_L1] = name;
        look["compositor"_L1] = compositor;
        look["settings"_L1] = settings;
        look["dots"_L1] = QJsonArray::fromStringList(dots);
        const QString id = newId(name);
        QStringList missed;
        QString picture = walls["*"_L1].toString();
        if (!QFileInfo(picture).isFile())
            for (const QJsonValue &one : walls)
                if (QFileInfo(one.toString()).isFile())
                    picture = one.toString();
        if (!QDir().mkpath(folder() + u'/' + id))
            return { u"disk"_s, {}, {} };
        if (QFileInfo(picture).isFile()) {
            const QString end = QFileInfo(picture).suffix().toLower();
            const QString copy = folder() + u'/' + id + u"/wallpaper."_s + (matches(end, "[a-z0-9]{1,5}") ? end : u"img"_s);
            if (!QFile::copy(picture, copy)) {
                QDir(folder() + u'/' + id).removeRecursively();
                return { u"disk"_s, {}, {} };
            }
            // A picture of the Nix store cannot be changed, so not deleted either.
            QFile::setPermissions(copy, QFile::ReadOwner | QFile::WriteOwner);
        } else if (!shell.isEmpty())
            missed << u"wallpaper"_s; // a plain color
        return { store(id, clean(look)) ? QString() : u"disk"_s, missed, id };
    }, [this](const Result &result) { if (result.problem.isEmpty()) m_current = result.id; });
}

// ---- Putting one on ---- //

void Looks::put(const QJsonObject &look, const QString &id, const QString &current)
{
    const QVariantMap settings = m_desk.read();
    run(u"apply"_s, [=, shell = m_shell, now = m_current]() -> Result {
        bool good = false;
        QJsonObject old = capture(shell, &good);
        if (!good)
            return { u"shell"_s, {}, {} };
        old["settings"_L1] = QJsonObject::fromVariantMap(settings);
        old["now"_L1] = current;
        old["last"_L1] = now;
        // Without a way back, nothing changes.
        if (!QDir().mkpath(folder()) || !ConfigText::writeText(folder() + before, QString::fromUtf8(QJsonDocument(old).toJson())))
            return { u"disk"_s, {}, {} };
        return { {}, wear(shell, look, id), {} };
    }, [=, this](const Result &result) {
        if (!result.problem.isEmpty())
            return;
        m_current = current;
        m_missed += m_desk.write(look["settings"_L1].toObject().toVariantMap(), look["received"_L1].toBool());
        // Without a shell, each part that is not there is said once.
        m_missed.removeDuplicates();
    });
}

void Looks::apply(const QString &id)
{
    const QString file = folder() + u'/' + id + u"/look.json"_s;
    if (m_busy.isEmpty() && known(id) && QFileInfo::exists(file))
        put(clean(readObject(file)), id, id);
}

void Looks::goBack()
{
    const QJsonObject old = readObject(folder() + before);
    if (m_busy.isEmpty() && !old.isEmpty())
        put(old, u"before"_s, old["last"_L1].toString());
}

void Looks::remove(const QString &id)
{
    if (!m_busy.isEmpty() || !known(id))
        return;
    run(u"save"_s, [id, shell = m_shell]() -> Result {
        bool good = false;
        const QJsonObject look = capture(shell, &good);
        if (!QFile::remove(folder() + u'/' + id + u"/look.json"_s))
            return { u"disk"_s, {}, {} };
        QStringList used { look["colors"_L1]["_file"_L1].toString() };
        for (const QJsonValue &path : look["_walls"_L1].toObject())
            used << path.toString();
        // When the shell does not say what it shows, the pictures wait for the next time.
        if (good && !shell.isEmpty())
            sweep(used);
        return {};
    }, [](const Result &) {});
}

// ---- Files for a friend ---- //

QByteArray Looks::pack(const QString &id)
{
    QJsonObject look = clean(readObject(folder() + u'/' + id + u"/look.json"_s));
    look.remove("received"_L1);
    if (QFile picture(pictureOf(id)); picture.open(QIODevice::ReadOnly))
        if (const QByteArray bytes = bare(picture.readAll()); !bytes.isEmpty())
            look["picture"_L1] = QString::fromLatin1(bytes.toBase64());
    return QJsonDocument(look).toJson(QJsonDocument::Compact);
}

QString Looks::unpack(const QByteArray &file, QString *id)
{
    const QJsonObject given = QJsonDocument::fromJson(file).object();
    if (!given["format"_L1].isDouble() || !given["name"_L1].isString())
        return u"file"_s;
    if (given["format"_L1].toInt() > format)
        return u"newer"_s;
    QJsonObject look = clean(given);
    look["received"_L1] = true;
    const QString name = newId(look["name"_L1].toString());
    QByteArray picture;
    if (const QString text = given["picture"_L1].toString(); !text.isEmpty()) {
        // Drawn again here: only the pixels of the file go further.
        picture = bare(QByteArray::fromBase64(text.toLatin1()));
        if (picture.isEmpty())
            return u"file"_s;
    }
    if (!store(name, look))
        return u"disk"_s;
    if (!picture.isEmpty())
        if (QSaveFile out(folder() + u'/' + name + u"/wallpaper.jpg"_s); !out.open(QIODevice::WriteOnly) || out.write(picture) != picture.size() || !out.commit()) {
            QDir(folder() + u'/' + name).removeRecursively();
            return u"disk"_s;
        }
    *id = name;
    return {};
}

void Looks::send(const QString &id, const QUrl &file)
{
    if (!m_busy.isEmpty() || !known(id) || !file.isLocalFile())
        return;
    QString path = file.toLocalFile();
    if (!path.endsWith(".nihility-look"_L1))
        path += u".nihility-look"_s;
    run(u"export"_s, [id, path]() -> Result {
        const QByteArray bytes = pack(id);
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
            return { u"disk"_s, {}, {} };
        // A video, or a kind of picture that cannot be drawn again: the friend gets the rest.
        const bool bald = !pictureOf(id).isEmpty() && !QJsonDocument::fromJson(bytes).object().contains("picture"_L1);
        return { {}, bald ? QStringList { u"wallpaper"_s } : QStringList(), {} };
    }, [this, path](const Result &result) { m_sent = result.problem.isEmpty() ? path : QString(); });
}

void Looks::receive(const QUrl &file)
{
    if (!m_busy.isEmpty() || !file.isLocalFile())
        return;
    run(u"import"_s, [path = file.toLocalFile()]() -> Result {
        QFile in(path);
        if (in.size() > largestFile)
            return { u"big"_s, {}, {} };
        if (!in.open(QIODevice::ReadOnly))
            return { u"file"_s, {}, {} };
        Result result;
        result.problem = unpack(in.read(largestFile), &result.id);
        return result;
    }, [](const Result &) {});
}
