#include "iconthemes.h"

#include "configtext.h"
#include "folderpaint.h"

#include <QDir>
#include <QFile>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QUrl>
#include <QtConcurrent>

using namespace Qt::StringLiterals;

namespace {

const QString data = u":/qt/qml/NihilityCenter/data/"_s;

QString configFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
}

QJsonObject readObject(const QString &path)
{
    return QJsonDocument::fromJson(ConfigText::readText(path).toUtf8()).object();
}

QString findIn(const QStringList &folders, const QString &theme, const QString &icon, bool parents, QStringList *seen)
{
    if (theme.isEmpty() || theme.contains(u'/') || icon.contains(u'/') || seen->contains(theme) || seen->size() > 12)
        return {};
    *seen << theme;
    QStringList next;
    for (const QString &folder : folders) {
        const QString root = folder + u'/' + theme;
        const auto index = FolderPaint::readIndex(root + u"/index.theme"_s);
        if (index.isEmpty())
            continue;
        const auto main = index[u"Icon Theme"_s];
        next += main[u"Inherits"_s].split(u',', Qt::SkipEmptyParts);
        QString best;
        int nearest = 0;
        for (const QString &entry : main[u"Directories"_s].split(u',', Qt::SkipEmptyParts)) {
            const QString place = entry.trimmed();
            const auto about = index[place];
            if (about.value(u"Scale"_s, u"1"_s) != "1"_L1)
                continue;
            const int size = about[u"Size"_s].toInt();
            const bool fits = about[u"Type"_s] == "Scalable"_L1 && about.value(u"MinSize"_s, about[u"Size"_s]).toInt() <= 64 && about.value(u"MaxSize"_s, about[u"Size"_s]).toInt() >= 64;
            const int distance = fits ? 0 : std::abs(size - 64);
            if (!best.isEmpty() && distance >= nearest)
                continue;
            for (const auto end : { ".svg", ".png" })
                if (const QString file = root + u'/' + place + u'/' + icon + QLatin1StringView(end); QFileInfo(file).isFile()) {
                    best = file;
                    nearest = distance;
                    break;
                }
        }
        if (!best.isEmpty())
            return best;
    }
    for (const QString &parent : std::as_const(next))
        if (const QString file = parents ? findIn(folders, parent.trimmed(), icon, true, seen) : QString(); !file.isEmpty())
            return file;
    return {};
}

} // namespace

IconThemes::IconThemes(const QString &shell, QObject *parent)
    : QObject(parent)
    , m_shell(shell)
{
}

// ---- Themes ---- //

QStringList IconThemes::folders()
{
    QStringList list { QDir::homePath() + u"/.icons"_s };
    for (const QString &folder : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        list << folder + u"/icons"_s;
    // A session that is older than the theme does not know its folder.
    list << u"/etc/profiles/per-user/%1/share/icons"_s.arg(qEnvironmentVariable("USER")) << u"/run/current-system/sw/share/icons"_s;
    list.removeDuplicates();
    return list;
}

QString IconThemes::family(const QString &theme)
{
    static const QRegularExpression end(u"[-_](dark|light)$"_s, QRegularExpression::CaseInsensitiveOption);
    return FolderPaint::base(theme).remove(end);
}

QString IconThemes::version(const QStringList &folders, const QString &family, bool dark)
{
    if (family.isEmpty() || family.contains(u'/'))
        return {};
    const auto there = [&folders](const QString &name) {
        return std::any_of(folders.begin(), folders.end(), [&name](const QString &folder) { return QFileInfo::exists(folder + u'/' + name + u"/index.theme"_s); });
    };
    const auto one = [&](const QString &word) {
        for (const QString &name : { family + u'-' + word, family + u'-' + word.toLower(), family + u'_' + word.toLower() })
            if (there(name))
                return name;
        return QString();
    };
    const QString wanted = one(dark ? u"Dark"_s : u"Light"_s);
    return !wanted.isEmpty() ? wanted : there(family) ? family : one(dark ? u"Light"_s : u"Dark"_s);
}

QStringList IconThemes::installed(const QStringList &folders)
{
    QStringList names;
    for (const QString &folder : folders)
        for (const QString &theme : QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString name = family(theme);
            // The painted ones, and the versions for the panel of GNOME.
            static const QRegularExpression aside(u"[-_](light|dark)-?panel$"_s, QRegularExpression::CaseInsensitiveOption);
            // Some packages only hold a few icons for another theme, and the pointers are in the same folders.
            if (FolderPaint::base(theme) == theme && !aside.match(theme).hasMatch() && theme != "hicolor"_L1 && !names.contains(name) && !find({ folder }, theme, u"folder"_s, false).isEmpty())
                names << name;
        }
    names.sort(Qt::CaseInsensitive);
    return names;
}

QString IconThemes::find(const QStringList &folders, const QString &theme, const QString &icon, bool parents)
{
    QStringList seen;
    return findIn(folders, theme, icon, parents, &seen);
}

QString IconThemes::inUse()
{
    for (const auto version : { "3", "4" })
        if (const QString name = QSettings(configFolder() + u"/gtk-%1.0/settings.ini"_s.arg(QLatin1StringView(version)), QSettings::IniFormat).value(u"Settings/gtk-icon-theme-name"_s).toString(); !name.isEmpty())
            return name;
    if (const QString name = readObject(configFolder() + u"/qtengine/config.json"_s)["theme"_L1]["iconTheme"_L1].toString(); !name.isEmpty())
        return name;
    return u"Adwaita"_s;
}

void IconThemes::refresh()
{
    const QStringList places = folders();
    const QStringList here = installed(places);
    m_themes.clear();
    for (const QString &name : here)
        m_themes << QVariantMap { { u"id"_s, name }, { u"installed"_s, true } };
    QFile file(data + u"iconthemes.json"_s);
    if (file.open(QIODevice::ReadOnly))
        for (const QJsonValue &one : QJsonDocument::fromJson(file.readAll()).array())
            if (!here.contains(one["id"_L1].toString()))
                m_themes << QVariantMap { { u"id"_s, one["id"_L1].toString() }, { u"installed"_s, false }, { u"package"_s, one["package"_L1].toString() } };
    if (!m_busy) {
        const QString theme = inUse();
        m_current = family(theme);
        m_painted = canPaint() && painted(m_shell);
        // DMS knows more packs with its plugins: then the name says that it is painted.
        m_plain = !FolderPaint::known(FolderPaint::base(theme)) && FolderPaint::base(theme) == theme && !ofDms(theme);
    }
    emit changed();
}

// ---- Choice ---- //

void IconThemes::run(const std::function<QString()> &work, const std::function<void()> &done)
{
    m_busy = true;
    m_problem.clear();
    emit changed();
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, done] {
        watcher->deleteLater();
        m_problem = watcher->result();
        m_busy = false;
        if (m_problem.isEmpty())
            done();
        emit changed();
    });
    watcher->setFuture(QtConcurrent::run(work));
}

bool IconThemes::painted(const QString &shell)
{
    return shell == "noctalia"_L1 ? FolderPaint::on() : shell == "dms"_L1 && readObject(configFolder() + u"/dms/settings.json"_s)["iconFolderRecolor"_L1].toBool();
}

QString IconThemes::setPainted(const QString &shell, bool on)
{
    return shell == "dms"_L1 ? ask(u"iconFolderRecolor"_s, on ? u"true"_s : u"false"_s) : FolderPaint::turn(on);
}

// Noctalia calls again at each change of color, also while this window works on it.
static QString lockFile()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/nihility-center"_s;
    QDir().mkpath(folder);
    return folder + u"/folders.lock"_s;
}

QString IconThemes::place(const QString &shell, const QString &theme)
{
    QLockFile lock(lockFile());
    lock.tryLock(20000);
    return dress(shell == "noctalia"_L1 && FolderPaint::on(), theme);
}

QString IconThemes::dress(bool paint, const QString &theme)
{
    const QString mine = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/icons"_s;
    const QString before = inUse(); // it changes below
    const QString name = paint ? FolderPaint::make(folders(), theme, FolderPaint::now(), mine) : theme;
    if (const QString problem = write(name); !problem.isEmpty())
        return problem;
    // An application that is slow to change still reads the one before.
    FolderPaint::clean(mine, paint ? QStringList { name, before } : QStringList());
    return {};
}

QString IconThemes::follow()
{
    QLockFile lock(lockFile());
    lock.tryLock(20000);
    // Read behind the lock: the last call always ends with the last colors.
    const FolderPaint::Colors colors = FolderPaint::now();
    if (!FolderPaint::on() || !colors.good())
        return {};
    const QString theme = version(folders(), family(inUse()), colors.dark);
    return theme.isEmpty() ? u"missing"_s : dress(true, theme);
}

QString IconThemes::use(const QString &shell, const QString &id, bool dark)
{
    const QStringList places = folders();
    const bool dms = shell == "dms"_L1;
    const QString theme = dms && ofDms(id) ? id : version(places, id, dark);
    if (theme.isEmpty())
        return u"missing"_s;
    if (!dms)
        return place(shell, theme);
    // With one theme for the day and one for the night, both change.
    const bool two = readObject(configFolder() + u"/dms/settings.json"_s)["iconThemePerMode"_L1].toBool();
    QString problem = ask(u"iconThemeDark"_s, two && !ofDms(id) ? version(places, id, true) : theme);
    if (problem.isEmpty() && two)
        problem = ask(u"iconThemeLight"_s, ofDms(id) ? id : version(places, id, false));
    return problem;
}

void IconThemes::choose(const QString &id, bool dark)
{
    const bool own = m_shell == "dms"_L1 && ofDms(id);
    if (m_busy || (!own && version(folders(), id, dark).isEmpty()))
        return;
    m_wish.clear();
    run([id, dark, shell = m_shell] { return use(shell, id, dark); }, [this, id, dark, own] {
        m_current = id;
        m_plain = !own && !FolderPaint::known(version(folders(), id, dark));
    });
}

void IconThemes::paint(bool on, bool dark)
{
    if (m_busy || !canPaint())
        return;
    run([on, dark, shell = m_shell] {
        QString problem = setPainted(shell, on);
        if (!problem.isEmpty() || shell == "dms"_L1)
            return problem;
        problem = use(shell, family(inUse()), dark);
        // Not dressed: the order given to Noctalia goes back to what the box says.
        if (!problem.isEmpty())
            setPainted(shell, !on);
        return problem;
    }, [this, on] { m_painted = on; });
}

void IconThemes::wishFor(const QString &id, bool dark)
{
    m_wish = id;
    m_dark = dark;
    emit changed();
}

void IconThemes::grant()
{
    if (m_wish.isEmpty())
        return;
    const QString id = m_wish;
    refresh();
    choose(id, m_dark);
}

// DMS keeps its own choice, and gives it to every toolkit.
QString IconThemes::ask(const QString &key, const QString &value)
{
    QProcess process;
    process.start(u"dms"_s, { u"ipc"_s, u"call"_s, u"settings"_s, u"set"_s, key, value });
    const bool good = process.waitForFinished(8000) && process.exitCode() == 0 && process.readAllStandardOutput().contains("SETTINGS_SET_SUCCESS");
    return good ? QString() : u"shell"_s;
}

QString IconThemes::withLine(const QString &text, const QString &section, const QString &key, const QString &value)
{
    QStringList lines = text.split(u'\n');
    const QString written = key + u'=' + value;
    qsizetype inside = -1;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString line = lines[i].trimmed();
        if (line.startsWith(u'['))
            inside = line == u'[' + section + u']' ? i : -1;
        else if (inside >= 0 && line.section(u'=', 0, 0).trimmed() == key && line.contains(u'=')) {
            lines[i] = written;
            return lines.join(u'\n');
        }
    }
    for (qsizetype i = 0; i < lines.size(); ++i)
        if (lines[i].trimmed() == u'[' + section + u']') {
            lines.insert(i + 1, written);
            return lines.join(u'\n');
        }
    return text + (text.isEmpty() || text.endsWith(u'\n') ? u""_s : u"\n"_s) + (text.trimmed().isEmpty() ? u""_s : u"\n"_s) + u'[' + section + u"]\n"_s + written + u'\n';
}

QString IconThemes::write(const QString &theme)
{
    const QString config = configFolder();
    QMap<QString, QString> texts;
    for (const auto version : { "3", "4" }) {
        const QString path = config + u"/gtk-%1.0/settings.ini"_s.arg(QLatin1StringView(version));
        texts[path] = withLine(ConfigText::readText(path), u"Settings"_s, u"gtk-icon-theme-name"_s, theme);
    }
    // These ones only when they are in use.
    for (const auto &[file, section, key] : { std::tuple { u"/qt5ct/qt5ct.conf"_s, u"Appearance"_s, u"icon_theme"_s }, { u"/qt6ct/qt6ct.conf"_s, u"Appearance"_s, u"icon_theme"_s }, { u"/kdeglobals"_s, u"Icons"_s, u"Theme"_s } })
        if (QFileInfo::exists(config + file))
            texts[config + file] = withLine(ConfigText::readText(config + file), section, key, theme);
    if (const QString path = config + u"/qtengine/config.json"_s; QFileInfo::exists(path)) {
        QJsonObject engine = readObject(path);
        // A file that cannot be read is not replaced.
        if (engine.isEmpty())
            return u"locked"_s;
        QJsonObject look = engine["theme"_L1].toObject();
        look["iconTheme"_L1] = theme;
        engine["theme"_L1] = look;
        texts[path] = QString::fromUtf8(QJsonDocument(engine).toJson());
    }

    // All of them, or none.
    for (auto it = texts.cbegin(); it != texts.cend(); ++it)
        if (!ConfigText::writable(it.key()))
            return u"locked"_s;
    // The open applications listen to this one. A configuration can lock it.
    QProcess process;
    process.start(u"dconf"_s, { u"write"_s, u"/org/gnome/desktop/interface/icon-theme"_s, u'\'' + QString(theme).replace(u'\\', u"\\\\"_s).replace(u'\'', u"\\'"_s) + u'\'' });
    if (!process.waitForFinished(5000) || process.exitCode() != 0)
        return u"locked"_s;
    QMap<QString, QString> before;
    for (auto it = texts.cbegin(); it != texts.cend(); ++it) {
        before[it.key()] = ConfigText::readText(it.key());
        QDir().mkpath(QFileInfo(it.key()).path());
        if (!ConfigText::writeText(it.key(), it.value())) {
            for (auto old = before.cbegin(); old != before.cend(); ++old)
                if (!old->isEmpty())
                    ConfigText::writeText(old.key(), *old);
            return u"locked"_s;
        }
    }
    return {};
}

// ---- Pictures ---- //

QImage FolderImages::requestImage(const QString &id, QSize *size, const QSize &wanted)
{
    const QString name = QUrl::fromPercentEncoding(id.section(u'/', 0, 0).toUtf8());
    const QString icon = id.section(u'/', 1, 1);
    const QStringList places = IconThemes::folders();
    QString file = IconThemes::find(places, IconThemes::version(places, name, true), icon);
    if (file.isEmpty())
        file = data + u"folders/"_s + name + u'/' + icon + u".svg"_s;
    const int side = std::clamp(wanted.width(), 16, 512);
    QImage image;
    if (file.endsWith(".svg"_L1)) {
        QSvgRenderer drawing(file);
        if (drawing.isValid()) {
            image = QImage(side, side, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            drawing.setAspectRatioMode(Qt::KeepAspectRatio);
            QPainter painter(&image);
            drawing.render(&painter);
        }
    } else
        image.load(file);
    if (size)
        *size = image.size();
    return image;
}
