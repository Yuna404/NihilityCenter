#include "folderpaint.h"

#include "configtext.h"

#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QThread>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {

// To change when the same colors give other pictures.
const QByteArray version = "1";
const QString mark = u"-nihility-"_s;

// "f", "b", "g": front, back, glyph. Several letters: one for each time the color comes in a picture, the last one stays.
struct Recipe {
    QStringList themes;
    QMap<QString, QString> colors; // none: the classes of Breeze
};

const QList<Recipe> &recipes()
{
    static const QList<Recipe> list = [] {
        const auto fronts = [](const char *colors) {
            QMap<QString, QString> map;
            for (const QString &color : QString::fromLatin1(colors).split(u' '))
                map[u'#' + color] = u"f"_s;
            return map;
        };
        QMap<QString, QString> tela = fronts("5294e2 4d4d4d 5677fc 795548 66bb6a bdbdbd ff9800 f06292 7e57c2 ef5350 ffca28 16a085 fb8441 44475a dd86e0 4d576a");
        tela[u"#bd93f9"_s] = u"b"_s;
        for (const auto white : { "#ffffff", "#666666", "#f8f8f2" })
            tela[QLatin1StringView(white)] = u"g"_s;
        return QList<Recipe> {
            { { u"Papirus"_s, u"Papirus-Dark"_s, u"Papirus-Light"_s, u"ePapirus*"_s }, { { u"#5294e2"_s, u"f"_s }, { u"#4877b1"_s, u"b"_s }, { u"#1d344f"_s, u"g"_s } } },
            { { u"breeze"_s, u"breeze-dark"_s }, {} },
            { { u"Adwaita"_s }, { { u"#3f8ae5"_s, u"bg"_s }, { u"#438de6"_s, u"bg"_s }, { u"#62a0ea"_s, u"b"_s }, { u"#a4caee"_s, u"f"_s }, { u"#afd4ff"_s, u"f"_s }, { u"#c0d5ea"_s, u"f"_s } } },
            // Not Tela-circle, whose folders are drawn in another way.
            { { u"Tela"_s, u"Tela-light"_s, u"Tela-dark"_s, u"Tela-black*"_s, u"Tela-blue*"_s, u"Tela-brown*"_s, u"Tela-green*"_s, u"Tela-grey*"_s, u"Tela-orange*"_s, u"Tela-pink*"_s, u"Tela-purple*"_s,
                  u"Tela-red*"_s, u"Tela-yellow*"_s, u"Tela-manjaro*"_s, u"Tela-ubuntu*"_s, u"Tela-dracula*"_s, u"Tela-nord*"_s },
                tela },
            { { u"Colloid"_s, u"Colloid-*"_s },
                fronts("60c0f0 ba68c8 f06292 f44336 fb8c00 ffd600 66bb6a 4db6ac 89a3c2 c89dbf dc98b1 d4878f dca493 eac985 a0c082 83b9b8 757a99 6272a4 bd93f9 ff79c6 ff5555 ffb86c "
                       "f1fa8c 50fa7b 50fae9 83a598 d386cd d3869b fb4934 fe8019 fabd2f b8bb26 8ec07c 868686 7fbbb3 d699b6 e67e80 e69875 dbbc7f a7c080 83c092 7a8478 8caaee ca9ee6 "
                       "f4b8e4 ea999c ef9f76 a6d189 81c8be 7c7f93") },
        };
    }();
    return list;
}

const Recipe *recipeOf(const QString &theme)
{
    for (const Recipe &recipe : recipes())
        for (const QString &pattern : recipe.themes)
            if (QRegularExpression(QRegularExpression::wildcardToRegularExpression(pattern)).match(theme).hasMatch())
                return &recipe;
    return nullptr;
}

// Breeze has classes instead of colors, for the ones of KDE.
QString recolorBreeze(const QString &svg, const FolderPaint::Colors &colors)
{
    static const QRegularExpression tags(u"<[A-Za-z][^<>]*>"_s);
    static const QRegularExpression accent(u"\\s+class=\"ColorScheme-Accent\""_s);
    static const QRegularExpression text(u"\\s+class=\"ColorScheme-Text\""_s);
    static const QRegularExpression opacity(u"\\s*fill-opacity:\\s*[0-9.]+;?"_s);
    static const QRegularExpression backStyle(u"fill-opacity:\\s*0?\\.33\\b"_s);
    static const QRegularExpression backAttribute(u"fill-opacity=\"0?\\.33\""_s);
    static const QRegularExpression ownFill(u"(^|[\\s\";])fill\\s*[:=]"_s);
    const QString current = u"currentColor"_s;
    QString out;
    qsizetype from = 0;
    bool changed = false;
    for (auto it = tags.globalMatch(svg); it.hasNext();) {
        const auto match = it.next();
        QString tag = match.captured();
        if (tag.contains(accent) && tag.contains(current)) {
            changed = true;
            tag.remove(accent).replace(current, colors.front);
        } else if (tag.contains(text) && tag.contains(current))
            tag.remove(opacity).replace(u";\""_s, u"\""_s).remove(text).replace(current, colors.glyph);
        else if (!tag.contains("class="_L1) && !tag.contains(ownFill))
            tag.replace(backStyle, u"fill:"_s + colors.back).replace(backAttribute, u"fill=\"%1\""_s.arg(colors.back)); // a black shape that lets the folder show
        out += QStringView(svg).sliced(from, match.capturedStart() - from) + tag;
        from = match.capturedEnd();
    }
    return changed ? out + QStringView(svg).sliced(from) : QString();
}

QString config()
{
    // Not "nihility-", which is for the templates of the Matugen page.
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/noctalia/nihility_folders.toml"_s;
}

QString output()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/nihility-center/folders.json"_s;
}

} // namespace

namespace FolderPaint {

QMap<QString, QMap<QString, QString>> readIndex(const QString &path)
{
    QMap<QString, QMap<QString, QString>> index;
    QString section;
    for (const QString &line : ConfigText::readText(path).split(u'\n')) {
        const QString text = line.trimmed();
        if (text.startsWith(u'[') && text.endsWith(u']'))
            section = text.sliced(1, text.size() - 2);
        else if (!text.startsWith(u'#') && text.contains(u'='))
            index[section].insert(text.section(u'=', 0, 0).trimmed(), text.section(u'=', 1).trimmed());
    }
    return index;
}

QString base(const QString &theme)
{
    static const QRegularExpression made(u"-(dms|nihility)-[0-9a-f]{8}$"_s);
    return QString(theme).remove(made);
}

bool known(const QString &theme)
{
    return recipeOf(theme) != nullptr;
}

Colors colors(const QString &front, const QString &glyph, bool dark)
{
    static const QRegularExpression hex(u"^#[0-9a-fA-F]{6}$"_s);
    if (!hex.match(front).hasMatch() || !hex.match(glyph).hasMatch())
        return {};
    // The back is the same color, 12 steps darker for the eye (L* of CIELAB).
    const QColor color(front);
    const auto line = [](double part) { return part <= 0.04045 ? part / 12.92 : std::pow((part + 0.055) / 1.055, 2.4); };
    const auto curve = [](double part) { return part <= 0.0031308 ? part * 12.92 : 1.055 * std::pow(part, 1 / 2.4) - 0.055; };
    const double red = line(color.redF()), green = line(color.greenF()), blue = line(color.blueF());
    const double light = 0.2126 * red + 0.7152 * green + 0.0722 * blue;
    const double step = light > 0.008856 ? 116 * std::cbrt(light) - 16 : light * 903.3;
    const double wanted = std::max(step - 12, 10.0);
    const double ratio = light > 0 ? std::min(1.0, std::pow((wanted + 16) / 116, 3) / light) : 1;
    return { color.name(), QColor::fromRgbF(curve(red * ratio), curve(green * ratio), curve(blue * ratio)).name(), QColor(glyph).name(), dark };
}

QString recolor(const QString &theme, const QString &svg, const Colors &colors)
{
    const Recipe *recipe = recipeOf(theme);
    if (!recipe)
        return {};
    if (recipe->colors.isEmpty())
        return recolorBreeze(svg, colors);
    static const QRegularExpression hex(u"#[0-9a-fA-F]{6}\\b"_s);
    QMap<QString, qsizetype> seen;
    QString out;
    qsizetype from = 0;
    bool front = false;
    for (auto it = hex.globalMatch(svg); it.hasNext();) {
        const auto match = it.next();
        const QString color = match.captured().toLower();
        const QString roles = recipe->colors.value(color);
        if (roles.isEmpty())
            continue;
        const QChar role = roles[std::min(seen[color]++, roles.size() - 1)];
        front |= role == u'f';
        out += QStringView(svg).sliced(from, match.capturedStart() - from) + (role == u'f' ? colors.front : role == u'b' ? colors.back : colors.glyph);
        from = match.capturedEnd();
    }
    // Without a front, it only shares a color with the folders.
    return front ? out + QStringView(svg).sliced(from) : QString();
}

QString make(const QStringList &folders, const QString &theme, const Colors &colors, const QString &into)
{
    if (!known(theme) || !colors.good())
        return theme;
    QString root;
    for (const QString &folder : folders)
        if (root.isEmpty() && QFileInfo::exists(folder + u'/' + theme + u"/index.theme"_s))
            root = folder + u'/' + theme;
    if (root.isEmpty())
        return theme;
    const auto index = readIndex(root + u"/index.theme"_s);

    // The real place holds the version of the pack.
    const QByteArray inputs = (QStringList { QString::fromLatin1(version), QFileInfo(root + u"/index.theme"_s).canonicalFilePath(), colors.front, colors.back, colors.glyph }).join(u'\n').toUtf8();
    const QString name = theme + mark + QString::fromLatin1(QCryptographicHash::hash(inputs, QCryptographicHash::Sha256).toHex().first(8));
    const QString place = into + u'/' + name;
    if (QFileInfo::exists(place + u"/index.theme"_s))
        return name;

    const QStringList filters { u"folder.*"_s, u"folder-*"_s, u"folder_*"_s, u"user-*"_s, u"inode-directory.*"_s, u"stock_folder.*"_s, u"gtk-directory.*"_s };
    const QMap<QString, QString> main = index[u"Icon Theme"_s];
    QMap<QString, QStringList> files; // of each directory
    QSet<QString> names;
    QStringList lists[2];
    const QString keys[2] { u"Directories"_s, u"ScaledDirectories"_s };
    for (int i = 0; i < 2; ++i)
        for (const QString &entry : main[keys[i]].split(u',', Qt::SkipEmptyParts)) {
            const QString folder = entry.trimmed();
            if (files.contains(folder) || folder.startsWith(u'/') || folder.split(u'/').contains(".."_L1) || !index.contains(folder))
                continue;
            const QStringList found = QDir(root + u'/' + folder).entryList(filters, QDir::Files);
            if (found.isEmpty())
                continue;
            files[folder] = found;
            lists[i] << folder;
            for (const QString &file : found)
                names << file.section(u'.', 0, -2);
        }
    // Papirus has each folder in thirty colors: "folder" is only a link to one of them, so the others stay where they are.
    QStringList variants;
    for (const QString &one : std::as_const(names))
        if (one.size() > 10 && one.startsWith("user-"_L1) && one.endsWith("-home"_L1)) // not "user-home"
            if (const QString color = one.sliced(5).chopped(5); names.contains(u"folder-"_s + color + u"-documents"_s))
                variants << color;
    const auto variant = [&variants](const QString &file) {
        const QString icon = file.section(u'.', 0, -2);
        return std::any_of(variants.begin(), variants.end(), [&icon](const QString &color) {
            for (const auto start : { "folder-"_L1, "user-"_L1 })
                if (icon.startsWith(start) && (icon.sliced(start.size()) == color || icon.sliced(start.size()).startsWith(color + u'-')))
                    return true;
            return false;
        });
    };

    // Ready in one go: no application sees half of it.
    const QString work = into + u"/.nihility-folders-new"_s;
    QDir(work).removeRecursively();
    const auto fail = [&work, &theme] {
        QDir(work).removeRecursively();
        return theme;
    };
    QMap<QString, QString> done; // the real file, and where its copy is
    bool painted = false;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const QString context = index[it.key()][u"Context"_s].toLower();
        const bool colored = context == "places"_L1 || context == "mimetypes"_L1 || context == "status"_L1;
        const QDir folder(work + u'/' + it.key());
        if (!folder.mkpath(u"."_s))
            return fail();
        for (const QString &file : *it) {
            const QFileInfo source(root + u'/' + it.key() + u'/' + file);
            if (variant(file) || source.size() > 1024 * 1024)
                continue;
            // The toolkits give their own color to the symbolic ones.
            const bool paints = colored && file.endsWith(".svg"_L1) && !file.endsWith("-symbolic.svg"_L1);
            const QString real = source.canonicalFilePath() + (paints ? u"*"_s : QString());
            const QString target = folder.filePath(file);
            if (const QString copy = done.value(real); !copy.isEmpty()) {
                if (!QFile::link(folder.relativeFilePath(copy), target))
                    return fail();
                continue;
            }
            // The ones that keep their colors are there too: without its own picture, "folder-new" would become the one of "folder".
            QFile from(source.filePath());
            if (!from.open(QIODevice::ReadOnly))
                continue;
            QByteArray content = from.readAll();
            if (paints)
                if (const QString text = recolor(theme, QString::fromUtf8(content), colors); !text.isEmpty()) {
                    content = text.toUtf8();
                    painted = true;
                }
            QFile to(target);
            if (!to.open(QIODevice::WriteOnly) || to.write(content) != content.size() || !to.flush())
                return fail();
            done[real] = target;
        }
    }
    if (!painted)
        return fail();

    QString text = u"[Icon Theme]\nName=%1\nComment=Made by Nihility Customisation\nInherits=%2,hicolor\nHidden=true\n"_s.arg(name, theme);
    for (const auto key : { "Example"_L1, "FollowsColorScheme"_L1 })
        if (main.contains(key))
            text += key + u'=' + main[key] + u'\n';
    for (int i = 0; i < 2; ++i)
        if (!lists[i].isEmpty())
            text += keys[i] + u'=' + lists[i].join(u',') + u'\n';
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        text += u"\n["_s + it.key() + u"]\n"_s;
        const auto section = index[it.key()];
        for (auto value = section.cbegin(); value != section.cend(); ++value)
            text += value.key() + u'=' + *value + u'\n';
    }
    if (!ConfigText::writeText(work + u"/index.theme"_s, text) || !QDir().rename(work, place))
        return fail();
    return name;
}

void clean(const QString &folder, const QStringList &keep)
{
    static const QRegularExpression made(mark + u"[0-9a-f]{8}$"_s);
    for (const QString &theme : QDir(folder).entryList({ u'*' + mark + u'*' }, QDir::Dirs | QDir::NoSymLinks))
        if (made.match(theme).hasMatch() && !keep.contains(theme))
            QDir(folder + u'/' + theme).removeRecursively();
}

// ---- Noctalia ---- //

bool on()
{
    return QFileInfo::exists(config());
}

Colors now()
{
    const QJsonObject read = QJsonDocument::fromJson(ConfigText::readText(output()).toUtf8()).object();
    return colors(read["front"_L1].toString(), read["glyph"_L1].toString(), read["mode"_L1].toString() != "light"_L1);
}

QString turn(bool wanted)
{
    if (!wanted) {
        const bool gone = !on() || QFile::remove(config());
        QFile::remove(output());
        return gone ? QString() : u"locked"_s;
    }
    if (on() && now().good())
        return {};
    const QString input = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/nihility-center/folders-template.json"_s;
    if (!ConfigText::writable(config()))
        return u"locked"_s;
    // Without its file, Noctalia writes it again and calls us.
    QFile::remove(output());
    for (const QString &path : { input, output(), config() })
        QDir().mkpath(QFileInfo(path).path());
    if (!ConfigText::writeText(input, u"{ \"mode\": \"{{ mode }}\", \"front\": \"{{ colors.primary.default.hex }}\", \"glyph\": \"{{ colors.on_primary.default.hex }}\" }\n"_s)
        || !ConfigText::writeText(config(), uR"(# Folders in the colors of the wallpaper. Made by Nihility Customisation, which deletes it when the box is off.
[theme.templates.user.nihility_folders]
input_path = "$XDG_DATA_HOME/nihility-center/folders-template.json"
output_path = "$XDG_CACHE_HOME/nihility-center/folders.json"
post_hook = "nihility-center --paint-folders"
)"_s)) {
        QFile::remove(config());
        return u"locked"_s;
    }
    for (int i = 0; i < 100; ++i) {
        if (now().good())
            return {};
        QThread::msleep(100);
    }
    QFile::remove(config());
    return u"colors"_s;
}

} // namespace FolderPaint
