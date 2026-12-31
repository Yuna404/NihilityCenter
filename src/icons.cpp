#include "icons.h"

#include <QDir>
#include <QFile>
#include <QIcon>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QtEndian>

using namespace Qt::StringLiterals;

namespace {

// Where the pointers are, the folders of the person first.
QStringList folders()
{
    QStringList list { QDir::homePath() + u"/.icons"_s };
    for (const QString &folder : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        list << folder + u"/icons"_s;
    for (QString folder : qEnvironmentVariable("XCURSOR_PATH").split(u':', Qt::SkipEmptyParts))
        list << (folder.startsWith(u'~') ? folder.replace(0, 1, QDir::homePath()) : folder);
    list.removeDuplicates();
    return list;
}

QStringList inherited(const QString &index)
{
    QFile file(index);
    if (file.open(QIODevice::ReadOnly))
        for (const QByteArray &line : file.read(1 << 16).split('\n'))
            if (const QString text = QString::fromUtf8(line).simplified(); text.startsWith("Inherits"_L1) && text.contains(u'=')) {
                QStringList names = text.section(u'=', 1).split(u',', Qt::SkipEmptyParts);
                for (QString &name : names)
                    name = name.trimmed();
                return names;
            }
    return {};
}

// The file of a pointer, in this theme or in the ones it is made from.
QString find(const QStringList &places, const QString &theme, const QStringList &names, QStringList *seen)
{
    if (theme.isEmpty() || theme.contains(u'/') || seen->contains(theme) || seen->size() > 8)
        return {};
    *seen << theme;
    for (const QString &place : places)
        for (const QString &name : names)
            if (const QString file = place + u'/' + theme + u"/cursors/"_s + name; QFileInfo(file).isFile())
                return file;
    for (const QString &place : places)
        for (const QString &parent : inherited(place + u'/' + theme + u"/index.theme"_s))
            if (const QString file = find(places, parent, names, seen); !file.isEmpty())
                return file;
    return {};
}

} // namespace

// ---- Applications ---- //

AppIcons::AppIcons()
    : QQuickImageProvider(Pixmap)
{
    // Niri and Umbriel do not say which icons to use: the ones of GTK, or a big family that is installed.
    if (!QIcon::themeName().isEmpty() && QIcon::themeName() != "hicolor"_L1)
        return;
    QStringList names;
    for (const auto version : { "4", "3" })
        names << QSettings(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + u"/gtk-%1.0/settings.ini"_s.arg(QLatin1StringView(version)), QSettings::IniFormat).value(u"Settings/gtk-icon-theme-name"_s).toString();
    for (const QString &name : names << u"breeze"_s << u"Papirus"_s << u"Adwaita"_s)
        for (const QString &folder : QIcon::themeSearchPaths())
            if (!name.isEmpty() && QFile::exists(folder + u'/' + name + u"/index.theme"_s)) {
                QIcon::setThemeName(name);
                return;
            }
}

QString AppIcons::known(const QString &name)
{
    for (const QString &one : { name, name.toLower(), name.section(u'.', -1).toLower() })
        if (!one.isEmpty() && QIcon::hasThemeIcon(one))
            return one;
    return {};
}

QPixmap AppIcons::requestPixmap(const QString &id, QSize *size, const QSize &wanted)
{
    const QString name = QUrl::fromPercentEncoding(id.toUtf8());
    const int side = std::clamp(wanted.width(), 16, 512);
    const QPixmap picture = (name.startsWith(u'/') ? QIcon(name) : QIcon::fromTheme(known(name))).pixmap(QSize(side, side), 1.0);
    if (size)
        *size = picture.size();
    return picture;
}

// ---- Pointers ---- //

QStringList PointerImages::themes()
{
    QStringList names;
    for (const QString &folder : folders())
        for (const QString &name : QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (QFileInfo::exists(folder + u'/' + name + u"/cursors"_s) && !names.contains(name))
                names << name;
    names.sort(Qt::CaseInsensitive);
    return names;
}

QImage PointerImages::read(const QByteArray &data, int wanted)
{
    const auto number = [&data](qsizetype place) { return place >= 0 && place + 4 <= data.size() ? qFromLittleEndian<quint32>(data.constData() + place) : 0u; };
    if (!data.startsWith("Xcur"))
        return {};
    // The table: what it is, its size, its place. The first picture of each size is the still one.
    constexpr quint32 picture = 0xfffd0002;
    qsizetype best = -1;
    int nearest = 0;
    const quint32 count = std::min(number(12), 4096u);
    for (quint32 i = 0; i < count; ++i) {
        const qsizetype row = number(4) + 12 * qsizetype(i);
        const int distance = std::abs(int(number(row + 4)) - wanted);
        if (number(row) == picture && (best < 0 || distance < nearest)) {
            best = number(row + 8);
            nearest = distance;
        }
    }
    const quint32 width = number(best + 16);
    const quint32 height = number(best + 20);
    const qsizetype pixels = best + 36;
    if (best < 0 || width == 0 || height == 0 || width > 1024 || height > 1024 || pixels + qsizetype(width) * height * 4 > data.size())
        return {};
    QImage image(int(width), int(height), QImage::Format_ARGB32_Premultiplied);
    for (quint32 y = 0; y < height; ++y)
        for (quint32 x = 0; x < width; ++x)
            reinterpret_cast<quint32 *>(image.scanLine(int(y)))[x] = number(pixels + (qsizetype(y) * width + x) * 4);
    return image;
}

QImage PointerImages::requestImage(const QString &id, QSize *size, const QSize &wanted)
{
    // Each theme has its own names.
    static const QHash<QString, QStringList> shapes {
        { u"arrow"_s, { u"left_ptr"_s, u"default"_s, u"arrow"_s } },
        { u"hand"_s, { u"pointer"_s, u"hand2"_s, u"hand1"_s, u"hand"_s, u"pointing_hand"_s } },
        { u"text"_s, { u"text"_s, u"xterm"_s, u"ibeam"_s } },
        { u"wait"_s, { u"wait"_s, u"watch"_s, u"progress"_s, u"left_ptr_watch"_s } },
    };
    const QString theme = QUrl::fromPercentEncoding(id.section(u'/', 0, 0).toUtf8());
    const QStringList places = folders();
    QStringList seen;
    QFile file(find(places, theme.isEmpty() ? u"default"_s : theme, shapes.value(id.section(u'/', 1, 1)), &seen));
    QImage image;
    if (!file.fileName().isEmpty() && file.open(QIODevice::ReadOnly))
        image = read(file.read(32 << 20), wanted.width() > 0 ? wanted.width() : 32);
    if (size)
        *size = image.size();
    return image;
}
