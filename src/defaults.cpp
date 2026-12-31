#include "defaults.h"

#include "configtext.h"
#include "desktop.h"

#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

const QString chosenGroup = u"Default Applications"_s;
const QString addedGroup = u"Added Associations"_s;
const QString removedGroup = u"Removed Associations"_s;

QStringList split(const QString &value)
{
    QStringList list = value.split(u';', Qt::SkipEmptyParts);
    for (QString &one : list)
        one = one.trimmed();
    return list;
}

QString home()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
}

// In the order of the specification: the person, then the system, and in each folder the desktop in use first.
QStringList places()
{
    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower().split(u':', Qt::SkipEmptyParts);
    QStringList folders = QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation);
    folders << QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    QStringList list;
    for (const QString &folder : folders) {
        for (const QString &desktop : desktops)
            if (!desktop.contains(u'/'))
                list << folder + u'/' + desktop + u"-mimeapps.list"_s;
        list << folder + u"/mimeapps.list"_s;
    }
    list.removeDuplicates();
    return list;
}

} // namespace

Defaults::Defaults(QObject *parent)
    : QObject(parent)
{
    QFile file(u":/qt/qml/NihilityCenter/data/filetypes.json"_s);
    if (!file.open(QIODevice::ReadOnly))
        return;
    for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).array()) {
        Kind kind { value["id"_L1].toString(), value["icon"_L1].toString(), {} };
        // The name of a type can change with the version of shared-mime-info.
        for (const QString &type : value["types"_L1].toVariant().toStringList())
            if (type.startsWith("x-scheme-handler/"_L1))
                kind.types << type;
            else if (const QMimeType known = m_types.mimeTypeForName(type); known.isValid() && !kind.types.contains(known.name()))
                kind.types << known.name();
        m_groups << kind;
    }
}

// ---- Reading ---- //

void Defaults::refresh()
{
    m_apps.clear();
    m_places.clear();
    m_files.clear();

    const QString language = QLocale().name().section(u'_', 0, 0);
    for (const QString &folder : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
        QStringList files;
        QDirIterator it(folder, { u"*.desktop"_s }, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext())
            files << it.next();
        files.sort();
        for (const QString &file : std::as_const(files)) {
            // A file in a folder: kde/okular.desktop is kde-okular.desktop.
            const QString id = file.mid(folder.size() + 1).replace(u'/', u'-');
            if (m_places.contains(id))
                continue;
            const QMap<QString, QString> entry = readDesktop(file);
            const QString program = entry.value(u"TryExec"_s);
            const bool gone = entry.value(u"Hidden"_s) == "true"_L1 || entry.value(u"Type"_s) != "Application"_L1 || entry.value(u"Exec"_s).isEmpty()
                || (!program.isEmpty() && !QFileInfo::exists(program) && QStandardPaths::findExecutable(program).isEmpty());
            // It still hides the same one in the next folders.
            m_places.insert(id, gone ? -1 : m_apps.size());
            if (gone)
                continue;
            App app { id, entry.value(u"Name["_s + language + u']', entry.value(u"Name"_s, id.chopped(8))), entry.value(u"Icon"_s, id.chopped(8)),
                split(entry.value(u"MimeType"_s)), entry.value(u"NoDisplay"_s) != "true"_L1 };
            m_apps << app;
        }
    }

    for (const QString &path : places()) {
        File file { path, {}, {}, {} };
        QHash<QString, QStringList> *group = nullptr;
        for (const QString &line : ConfigText::readText(path).split(u'\n')) {
            const QString text = line.trimmed();
            if (text.startsWith(u'['))
                group = text == u'[' + chosenGroup + u']' ? &file.chosen : text == u'[' + addedGroup + u']' ? &file.added : text == u'[' + removedGroup + u']' ? &file.removed : nullptr;
            else if (group && !text.startsWith(u'#') && text.contains(u'='))
                group->insert(text.section(u'=', 0, 0).trimmed(), split(text.section(u'=', 1)));
        }
        m_files << file;
    }

    m_kinds.clear();
    for (const Kind &kind : std::as_const(m_groups)) {
        QVariantList types;
        for (const QString &type : kind.types)
            types << describe(type);
        const QVariantMap first = types.value(0).toMap()[u"app"_s].toMap();
        const auto others = std::count_if(types.cbegin(), types.cend(), [&](const QVariant &type) { return type.toMap()[u"app"_s].toMap()[u"id"_s] != first[u"id"_s]; });
        m_kinds << QVariantMap { { u"id"_s, kind.id }, { u"icon"_s, kind.icon }, { u"app"_s, first }, { u"chosen"_s, types.value(0).toMap()[u"chosen"_s] }, { u"others"_s, int(others) }, { u"types"_s, types } };
    }
    emit changed();
}

QStringList Defaults::names(const QString &type) const
{
    const QMimeType known = m_types.mimeTypeForName(type);
    return known.isValid() ? QStringList { known.name() } + known.aliases() : QStringList { type };
}

QStringList Defaults::family(const QString &type) const
{
    QStringList list { type };
    for (const QString &parent : m_types.mimeTypeForName(type).allAncestors())
        if (parent != "application/octet-stream"_L1)
            list << parent;
    return list;
}

// Made for this type, or for any text when it is one. A document is also a zip file, but an archiver is not made for it.
bool Defaults::fits(const App &app, const QString &type) const
{
    const auto lists = [&app](const QStringList &names) { return std::any_of(names.cbegin(), names.cend(), [&](const QString &name) { return app.types.contains(name); }); };
    return lists(names(type)) || (type.section(u'/', 0, 0) != "image"_L1 && family(type).contains(u"text/plain"_s) && app.types.contains(u"text/plain"_s));
}

const Defaults::App *Defaults::find(const QString &id) const
{
    const qsizetype place = m_places.value(id, -1);
    return place < 0 ? nullptr : &m_apps[place];
}

// The first installed one, for the type itself and then for the types it is made from.
QString Defaults::current(const QString &type, bool *chosen) const
{
    for (const QString &one : family(type)) {
        const QStringList same = names(one);
        for (const File &file : m_files)
            for (const QString &name : same)
                for (const QString &id : file.chosen.value(name))
                    if (find(id)) {
                        *chosen = true;
                        return id;
                    }
        // Nobody chose: the first application that knows it.
        *chosen = false;
        QSet<QString> refused;
        for (const File &file : m_files)
            for (const QString &name : same) {
                for (const QString &id : file.added.value(name))
                    if (find(id) && !refused.contains(id))
                        return id;
                const QStringList removed = file.removed.value(name);
                refused.unite(QSet<QString>(removed.cbegin(), removed.cend()));
            }
        for (const App &app : m_apps)
            if (!refused.contains(app.id) && std::any_of(same.cbegin(), same.cend(), [&](const QString &name) { return app.types.contains(name); }))
                return app.id;
    }
    return {};
}

QVariantMap Defaults::describe(const App &app) const
{
    return { { u"id"_s, app.id }, { u"name"_s, app.name }, { u"icon"_s, app.icon } };
}

QVariantMap Defaults::describe(const QString &type) const
{
    const QMimeType known = m_types.mimeTypeForName(type);
    QStringList endings;
    for (const QString &suffix : known.suffixes())
        if (!endings.contains(suffix, Qt::CaseInsensitive))
            endings << suffix;
    // The one that people know first.
    static const QStringList usual { u"mov"_s, u"ogg"_s, u"ppt"_s, u"mpg"_s, u"py"_s, u"cpp"_s };
    std::stable_partition(endings.begin(), endings.end(), [](const QString &ending) { return usual.contains(ending); });
    bool chosen = false;
    const App *app = find(current(type, &chosen));
    return { { u"type"_s, type }, { u"name"_s, known.isValid() ? known.comment() : QString() }, { u"endings"_s, endings },
        { u"app"_s, app ? describe(*app) : QVariantMap() }, { u"chosen"_s, chosen } };
}

QVariantList Defaults::search(const QString &text) const
{
    QString wanted = text.trimmed().toLower();
    while (wanted.startsWith(u'*') || wanted.startsWith(u'.'))
        wanted.remove(0, 1);
    if (wanted.isEmpty())
        return {};
    // The exact extension, then the ones that start the same, then the names.
    QList<QPair<int, QString>> found;
    for (const QMimeType &type : m_types.allMimeTypes()) {
        const QStringList endings = type.suffixes();
        if (endings.contains(wanted, Qt::CaseInsensitive))
            found << qMakePair(0, type.name());
        else if (std::any_of(endings.cbegin(), endings.cend(), [&](const QString &ending) { return ending.startsWith(wanted, Qt::CaseInsensitive); }))
            found << qMakePair(1, type.name());
        else if (wanted.size() > 2 && !endings.isEmpty() && type.comment().contains(wanted, Qt::CaseInsensitive))
            found << qMakePair(2, type.name());
    }
    std::sort(found.begin(), found.end());
    QVariantList list;
    for (const auto &[rank, type] : found.first(std::min<qsizetype>(found.size(), 30)))
        list << describe(type);
    return list;
}

QVariantList Defaults::choices(const QString &kind) const
{
    const auto group = std::find_if(m_groups.cbegin(), m_groups.cend(), [&](const Kind &one) { return one.id == kind; });
    if (group == m_groups.cend())
        return {};
    bool chosen = false;
    const QString used = current(group->types.value(0), &chosen);
    QVariantList list;
    for (const App &app : m_apps) {
        const auto count = std::count_if(group->types.cbegin(), group->types.cend(), [&](const QString &type) { return fits(app, type); });
        // An editor also opens SVG pictures: that does not make it a viewer.
        if (count == 0 || (app.id != used && (!app.shown || (!fits(app, group->types.value(0)) && count * 2 <= group->types.size()))))
            continue;
        QVariantMap entry = describe(app);
        entry[u"count"_s] = int(count);
        list << entry;
    }
    std::stable_sort(list.begin(), list.end(), [](const QVariant &one, const QVariant &other) {
        const int here = one.toMap()[u"count"_s].toInt();
        const int there = other.toMap()[u"count"_s].toInt();
        return here != there ? here > there : one.toMap()[u"name"_s].toString().localeAwareCompare(other.toMap()[u"name"_s].toString()) < 0;
    });
    return list;
}

QVariantList Defaults::choicesFor(const QString &type) const
{
    QVariantList list;
    for (const App &app : m_apps) {
        if (!app.shown)
            continue;
        QVariantMap entry = describe(app);
        entry[u"fits"_s] = fits(app, type);
        list << entry;
    }
    std::sort(list.begin(), list.end(), [](const QVariant &one, const QVariant &other) {
        const bool here = one.toMap()[u"fits"_s].toBool();
        return here != other.toMap()[u"fits"_s].toBool() ? here : one.toMap()[u"name"_s].toString().localeAwareCompare(other.toMap()[u"name"_s].toString()) < 0;
    });
    return list;
}

// ---- Writing ---- //

QString Defaults::withEntry(const QString &text, const QString &group, const QString &type, const QStringList &apps)
{
    QStringList lines = text.split(u'\n');
    const QString entry = type + u'=' + apps.join(u';') + u';';
    qsizetype start = -1;
    qsizetype end = lines.size();
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString line = lines[i].trimmed();
        if (!line.startsWith(u'['))
            continue;
        if (start >= 0) {
            end = i;
            break;
        }
        if (line == u'[' + group + u']')
            start = i;
    }
    if (start < 0) {
        if (apps.isEmpty())
            return text;
        const QString before = text.trimmed();
        return (before.isEmpty() ? QString() : before + u"\n\n"_s) + u'[' + group + u"]\n"_s + entry + u'\n';
    }
    bool done = apps.isEmpty();
    for (qsizetype i = start + 1; i < end; ++i) {
        if (lines[i].trimmed().startsWith(u'#') || !lines[i].contains(u'=') || lines[i].section(u'=', 0, 0).trimmed() != type)
            continue;
        if (done) { // removed, or written twice
            lines.removeAt(i--);
            --end;
        } else {
            lines[i] = entry;
            done = true;
        }
    }
    if (!done) {
        while (end > start + 1 && lines[end - 1].trimmed().isEmpty())
            --end;
        lines.insert(end, entry);
        if (end + 1 == lines.size())
            lines << QString();
    }
    return lines.join(u'\n');
}

void Defaults::chooseKind(const QString &kind, const QString &app)
{
    const App *wanted = find(app);
    if (!wanted)
        return;
    for (const Kind &group : std::as_const(m_groups))
        if (group.id == kind) {
            QStringList types;
            std::copy_if(group.types.cbegin(), group.types.cend(), std::back_inserter(types), [&](const QString &type) { return fits(*wanted, type); });
            write(types, app);
            return;
        }
}

void Defaults::choose(const QString &type, const QString &app)
{
    if (find(app))
        write({ type }, app);
}

void Defaults::write(const QStringList &types, const QString &app)
{
    // Another program may have written since the last reading.
    refresh();
    m_problem.clear();
    if (types.isEmpty() || !find(app))
        return;
    const QStringList known = find(app)->types;

    QList<Before> changes;
    const QString main = home() + u"/mimeapps.list"_s;
    for (const File &file : std::as_const(m_files)) {
        // The file of one desktop is only touched where it would win.
        if (QFileInfo(file.path).path() != home())
            continue;
        const QString old = ConfigText::readText(file.path);
        QString text = old;
        for (const QString &type : types) {
            const QStringList same = names(type);
            for (const QString &name : same) {
                if (file.chosen.contains(name) || (file.path == main && name == type))
                    text = withEntry(text, chosenGroup, name, { app });
                if (QStringList removed = file.removed.value(name); removed.removeAll(app) > 0)
                    text = withEntry(text, removedGroup, name, removed);
            }
            // An application that does not say that it knows this type.
            if (file.path == main && std::none_of(same.cbegin(), same.cend(), [&](const QString &name) { return known.contains(name); })) {
                QStringList added = file.added.value(type);
                added.removeAll(app);
                text = withEntry(text, addedGroup, type, QStringList { app } + added);
            }
        }
        if (text != old)
            changes << Before { file.path, old, text, QFileInfo::exists(file.path) };
    }

    if (std::any_of(changes.cbegin(), changes.cend(), [](const Before &change) { return !ConfigText::writable(change.path); }))
        m_problem = u"locked"_s;
    else if (!changes.isEmpty()) {
        QDir().mkpath(home());
        QList<Before> done;
        for (const Before &change : std::as_const(changes)) {
            if (!ConfigText::writeText(change.path, change.now)) {
                m_problem = u"locked"_s;
                break;
            }
            done << change;
        }
        if (m_problem.isEmpty())
            m_before = done;
        else
            for (const Before &change : std::as_const(done))
                ConfigText::writeText(change.path, change.old);
    }
    refresh();
}

void Defaults::undo()
{
    m_problem.clear();
    for (const Before &change : std::exchange(m_before, {})) {
        // Somebody else changed it since: their choice stays.
        if (ConfigText::readText(change.path) != change.now)
            m_problem = u"other"_s;
        else if (!(change.existed ? ConfigText::writeText(change.path, change.old) : QFile::remove(change.path)))
            m_problem = u"locked"_s;
    }
    refresh();
}
