#include "compositor.h"

#include "desktop.h"
#include "icons.h"
#include "screens.h"
#include "suite.h"

#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrentRun>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace {

constexpr int historySize = 50;

QJsonObject table()
{
    QFile file(u":/qt/qml/NihilityCenter/data/compositor.json"_s);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// What Umbriel accepts, in the words of the version that is installed.
QHash<QString, QJsonObject> schema()
{
    QHash<QString, QJsonObject> found;
    QProcess process;
    process.start(u"umbriel"_s, { u"config"_s, u"schema"_s, u"--json"_s });
    if (process.waitForFinished(5000))
        for (const QJsonValue &entry : QJsonDocument::fromJson(process.readAllStandardOutput()).object()["options"_L1].toArray())
            found[entry["path"_L1].toString()] = entry.toObject();
    return found;
}

// What an application is for, when Nihility Hello speaks of it.
QString purpose(const QString &categories)
{
    const QStringList list = categories.split(u';');
    return list.contains("TerminalEmulator"_L1) ? u"terminal"_s : list.contains("FileManager"_L1) ? u"files"_s : list.contains("WebBrowser"_L1) ? u"browser"_s : QString();
}

// The applications of the menu, with the command that opens them.
QVariantList programs()
{
    QVariantList list;
    QSet<QString> seen;
    const QString language = QLocale().name().section(u'_', 0, 0);
    for (const QString &folder : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        for (const QString &file : QDir(folder).entryList({ u"*.desktop"_s }, QDir::Files)) {
            if (seen.contains(file))
                continue;
            seen.insert(file);
            const QMap<QString, QString> entry = readDesktop(folder + u'/' + file);
            if (entry.value(u"NoDisplay"_s) == "true"_L1 || entry.value(u"Hidden"_s) == "true"_L1 || entry.value(u"Type"_s) != "Application"_L1)
                continue;
            static const QRegularExpression field(u"\\s*(?<!%)%[a-zA-Z]"_s);
            const QString command = entry.value(u"Exec"_s).remove(field).replace(u"%%"_s, u"%"_s).trimmed();
            const QString name = entry.value(u"Name["_s + language + u']', entry.value(u"Name"_s));
            if (!command.isEmpty() && !name.isEmpty())
                list << QVariantMap { { u"name"_s, name }, { u"command"_s, entry.value(u"Terminal"_s) == "true"_L1 ? QString() : command }, { u"id"_s, file.chopped(8) },
                    { u"icon"_s, entry.value(u"Icon"_s, file.chopped(8)) }, { u"class"_s, entry.value(u"StartupWMClass"_s) }, { u"kind"_s, file == "nihility-tools.desktop"_L1 ? u"tools"_s : purpose(entry.value(u"Categories"_s)) } };
        }
    list.removeIf([](const QVariant &app) { return app.toMap()[u"command"_s].toString().isEmpty(); });
    std::sort(list.begin(), list.end(), [](const QVariant &one, const QVariant &other) {
        return one.toMap()[u"name"_s].toString().localeAwareCompare(other.toMap()[u"name"_s].toString()) < 0;
    });
    return list;
}

// The same windows.
bool same(const QVariantMap &one, const QVariantMap &other)
{
    return one[u"apps"_s] == other[u"apps"_s] && one[u"titles"_s] == other[u"titles"_s] && one[u"other"_s] == other[u"other"_s];
}

} // namespace

Compositor::Compositor(const QString &name, const QString &socket, QObject *parent)
    : QObject(parent)
    , m_name(name)
    , m_socket(socket)
{
}

Compositor::~Compositor() = default;

// ---- What Exists ---- //

Compositor::Catalog Compositor::describe(bool niri)
{
    Catalog catalog;
    const QJsonObject data = table();
    const QHash<QString, QJsonObject> known = niri ? QHash<QString, QJsonObject>() : schema();
    const QString own = niri ? u"niri"_s : u"umbriel"_s;

    const auto numeric = [](const QString &type) { return type == "int"_L1 || type == "float"_L1; };
    const auto add = [&](const QString &page, const QString &group, const Setting &setting, const QVariantMap &more) {
        QVariantMap entry { { u"id"_s, setting.id }, { u"group"_s, group }, { u"type"_s, setting.type }, { u"percent"_s, false } };
        entry.insert(more);
        QVariantList list = catalog.pages[page].toList();
        catalog.pages[page] = list << entry;
        catalog.settings << setting;
    };

    for (const QJsonValue &value : data["settings"_L1].toArray()) {
        const QJsonObject entry = value.toObject();
        Setting setting;
        setting.id = entry["id"_L1].toString();
        setting.opposite = entry["opposite"_L1].toBool();
        QVariantMap more;
        double from = 0;
        double to = 1;
        QJsonArray choices;
        if (niri) {
            const QJsonObject here = entry[own].toObject();
            if (here.isEmpty())
                continue;
            setting.path = here["path"_L1].toString().split(u'/');
            setting.kind = here["kind"_L1].toString();
            setting.type = here["type"_L1].toString();
            setting.fallback = here["default"_L1].toVariant();
            setting.opposite |= here["opposite"_L1].toBool();
            from = here["min"_L1].toDouble(0);
            to = here["max"_L1].toDouble(1);
            choices = here["values"_L1].toArray();
        } else {
            const QString path = entry[own].toString();
            const QJsonObject here = known.value(path);
            if (here.isEmpty()) // another version of Umbriel
                continue;
            setting.path = path.split(u'.');
            setting.kind = entry["kind"_L1].toString();
            setting.type = setting.kind.isEmpty() ? here["type"_L1].toString() : u"float"_s;
            if (setting.type == "float_or_table"_L1)
                setting.type = u"float"_s;
            if (setting.type == "string"_L1 && here.contains("values"_L1))
                setting.type = u"enum"_s;
            setting.fallback = here.contains("default"_L1) ? here["default"_L1].toVariant() : entry["fallback"_L1].toVariant();
            from = here["min"_L1].toDouble(0);
            to = here["max"_L1].toDouble(1);
            choices = here["values"_L1].toArray();
        }
        if (setting.id == "cursorTheme"_L1)
            setting.type = u"enum"_s;
        if (const QJsonArray usual = entry["values"_L1].toArray(); !usual.isEmpty()) { // the usual ones, any other is fine
            setting.type = u"enum"_s;
            choices = usual;
            more[u"free"_s] = true;
        }
        if (setting.kind == "speed"_L1) { // in milliseconds
            from = 80;
            to = 1200;
        }
        if (entry["percent"_L1].toBool())
            more[u"percent"_s] = true;
        if (numeric(setting.type)) {
            more[u"from"_s] = entry["least"_L1].toDouble(from);
            more[u"to"_s] = std::min(to, entry["most"_L1].toDouble(to));
            more[u"step"_s] = entry["step"_L1].toDouble(setting.type == "int"_L1 || to - from > 10 ? 1 : 0.05);
        }
        if (setting.type == "enum"_L1)
            more[u"choices"_s] = setting.id == "cursorTheme"_L1 ? QVariant(PointerImages::themes()) : choices.toVariantList();
        add(entry["page"_L1].toString(), entry["group"_L1].toString(), setting, more);
    }

    for (const QJsonValue &value : data["rules"_L1].toArray()) {
        QJsonObject entry = value.toObject();
        if (!entry.contains(own))
            continue;
        const QJsonObject here = niri ? entry[own].toObject() : QJsonObject { { u"path"_s, entry[own] } };
        if (!niri && !known.contains(u"window_rule[]."_s + here["path"_L1].toString()))
            continue;
        Setting setting;
        setting.id = entry["id"_L1].toString();
        setting.type = here["type"_L1].toString(entry["type"_L1].toString());
        setting.path = here["path"_L1].toString().split(niri ? u'/' : u'.');
        setting.kind = here["kind"_L1].toString();
        setting.word = here["word"_L1].toString();
        catalog.rules << setting;
        catalog.effects << QVariantMap { { u"id"_s, setting.id }, { u"group"_s, entry["group"_L1].toString() }, { u"percent"_s, entry["percent"_L1].toBool() }, { u"type"_s, entry["type"_L1].toString() }, { u"from"_s, entry["min"_L1].toDouble() }, { u"to"_s, entry["max"_L1].toDouble(1) },
            { u"step"_s, entry["step"_L1].toDouble(1) }, { u"choices"_s, entry["values"_L1].toArray().toVariantList() },
            { u"start"_s, entry.contains("start"_L1) ? entry["start"_L1].toVariant() : QVariant(true) },
            { u"against"_s, here["against"_L1].toString() } }; // cannot go in the same rule
    }

    for (const QJsonValue &value : data["actions"_L1].toArray()) {
        const QString action = value[own].toString();
        const int count = value["count"_L1].toInt();
        if (action.isEmpty())
            continue;
        for (int i = std::min(1, count); i <= count; ++i)
            catalog.actions << QVariantMap { { u"id"_s, value["id"_L1].toString() }, { u"group"_s, value["group"_L1].toString() }, { u"number"_s, i }, { u"action"_s, count ? action.arg(i) : action } };
    }
    catalog.commands = data["commands"_L1].toArray().toVariantList();
    catalog.apps = programs();
    return catalog;
}

// ---- Reading ---- //

Compositor::State Compositor::look(bool niri, const QList<Setting> &settings, const QList<Setting> &known)
{
    State state;
    const auto file = CompositorFile::open(niri, ConfigText::root(niri));
    for (const Setting &setting : settings) {
        QVariant value = file->get(setting);
        if (!value.isValid() || value.typeId() == QMetaType::QVariantMap)
            value = setting.fallback;
        if (setting.type == "bool"_L1)
            value = value.toBool() != setting.opposite;
        state.values[setting.id] = value;
    }
    for (const CompositorFile::Rule &rule : file->rules(known))
        state.rules << QVariantMap { { u"apps"_s, rule.apps }, { u"titles"_s, rule.titles }, { u"other"_s, rule.other }, { u"effects"_s, rule.effects }, { u"hidden"_s, rule.hidden }, { u"single"_s, rule.single } };
    state.startup = file->startup();
    const QMap<QString, QString> environment = file->environment();
    for (auto it = environment.cbegin(); it != environment.cend(); ++it)
        state.environment << QVariantMap { { u"name"_s, it.key() }, { u"value"_s, it.value() } };
    for (const CompositorFile::Shortcut &shortcut : file->shortcuts())
        state.shortcuts << QVariantMap { { u"keys"_s, shortcut.keys }, { u"action"_s, shortcut.action }, { u"command"_s, shortcut.command } };
    state.failed = file->failed();
    return state;
}

void Compositor::refresh()
{
    if (!available() || m_loading || m_busy)
        return;
    if (m_ready) {
        change({});
        return;
    }
    m_loading = true;
    auto *watcher = new QFutureWatcher<std::pair<Catalog, State>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        const auto [catalog, state] = watcher->result();
        m_pages = catalog.pages;
        m_effects = catalog.effects;
        m_actions = catalog.actions;
        m_commands = catalog.commands;
        m_apps = catalog.apps;
        m_settings = catalog.settings;
        m_ruleSettings = catalog.rules;
        m_state = state;
        m_problem = state.failed ? u"broken"_s : QString();
        m_who.clear();
        m_loading = false;
        m_ready = true;
        emit loaded();
        emit changed();
        next();
    });
    watcher->setFuture(QtConcurrent::run([niri = niri()] {
        const Catalog catalog = describe(niri);
        return std::make_pair(catalog, look(niri, catalog.settings, catalog.rules));
    }));
}

void Compositor::refreshPointers()
{
    QVariantList settings = m_pages[u"pointer"_s].toList();
    for (QVariant &setting : settings)
        if (QVariantMap about = setting.toMap(); about[u"id"_s] == "cursorTheme"_L1) {
            about[u"choices"_s] = PointerImages::themes();
            setting = about;
        }
    m_pages[u"pointer"_s] = settings;
    emit loaded();
}

void Compositor::refreshWindows()
{
    if (!available())
        return;
    auto *watcher = new QFutureWatcher<Screens::Replies>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QJsonValue reply = watcher->result().value(0);
        QVariantList list;
        int count = 0;
        for (const QJsonValue &window : niri() ? reply["Windows"_L1].toArray() : reply.toArray()) {
            const QVariantMap entry { { u"app"_s, window["app_id"_L1].toString() }, { u"title"_s, window["title"_L1].toString() } };
            if (entry[u"app"_s].toString().isEmpty())
                continue;
            ++count;
            if (!list.contains(entry))
                list << entry;
        }
        if (list != m_windows || count != m_windowCount) {
            m_windows = list;
            m_windowCount = count;
            emit windowsChanged();
        }
    });
    watcher->setFuture(QtConcurrent::run(&Screens::talk, m_socket, QList<QByteArray> { niri() ? "\"Windows\"\n" : "{\"cmd\":\"windows\"}\n" }));
}

// ---- Writing ---- //

// How many errors the compositor finds in the files.
int Compositor::errors(bool niri, const QString &root)
{
    QProcess process;
    process.start(niri ? u"niri"_s : u"umbriel"_s,
        niri ? QStringList { u"validate"_s, u"-c"_s, root } : QStringList { u"config"_s, u"validate"_s, u"--json"_s, u"-c"_s, root });
    // Without an answer, the compositor itself keeps its old settings when it finds an error.
    if (!process.waitForFinished(5000) || process.exitStatus() != QProcess::NormalExit)
        return 0;
    if (niri)
        return process.exitCode() != 0;
    const QJsonArray notes = QJsonDocument::fromJson(process.readAllStandardOutput()).object()["diagnostics"_L1].toArray();
    return int(std::count_if(notes.begin(), notes.end(), [](const QJsonValue &note) { return note["severity"_L1].toString() == "error"_L1; }));
}

void Compositor::putBack(Files *files)
{
    for (auto it = files->cbegin(); it != files->cend(); ++it)
        it->first.isNull() ? void(QFile::remove(it.key())) : void(ConfigText::writeText(it.key(), it->first));
    files->clear();
}

QString Compositor::work(bool niri, const QString &root, const Job &job, Files *files)
{
    const auto file = CompositorFile::open(niri, root);
    job(*file);
    if (file->failed())
        return u"broken"_s;
    if (file->changed().isEmpty())
        return {};
    // An error that was already there would hide the change: the compositor reads nothing until it is gone.
    if (QFileInfo::exists(root) && errors(niri, root) > 0)
        return u"broken"_s;

    const QMap<QString, QString> &texts = file->changed();
    for (auto it = texts.cbegin(); it != texts.cend(); ++it) {
        // A new main file that forgets the ones of the system would lose everything.
        if (!ConfigText::writable(it.key()) || (!QFileInfo::exists(it.key()) && ConfigText::seed(niri).isEmpty()))
            return u"locked"_s;
        const QString before = ConfigText::readText(it.key());
        files->insert(it.key(), { QFileInfo::exists(it.key()) ? (before.isNull() ? u""_s : before) : QString(), it.value() });
    }
    for (auto it = files->cbegin(); it != files->cend(); ++it)
        if (!QDir().mkpath(QFileInfo(it.key()).path()) || !ConfigText::writeText(it.key(), it->second)) {
            putBack(files);
            return u"locked"_s;
        }
    if (errors(niri, root) == 0)
        return {};
    putBack(files);
    return u"refused"_s;
}

void Compositor::change(const Job &job, const std::function<bool(const State &)> &kept)
{
    if (!available())
        return;
    m_wishes.enqueue({ job, kept });
    next();
}

// The rule that is shown at this place, and only this one.
void Compositor::change(int index, const Job &job)
{
    if (index < 0 || index >= m_state.rules.size())
        return;
    m_wishes.enqueue({ job, {}, false, index, m_state.rules[index].toMap() });
    next();
}

// One at a time: each change starts from the files that the one before wrote.
void Compositor::next()
{
    if (!m_ready || m_busy || m_wishes.isEmpty())
        return;
    m_busy = true;
    const Wish wish = m_wishes.dequeue();
    const Files last = wish.back && !m_history.isEmpty() ? m_history.takeLast() : Files();
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        finish(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([wish, last, niri = niri(), settings = m_settings, rules = m_ruleSettings] {
        Result result;
        if (wish.back) {
            // Somebody else wrote in the file since: their text is not thrown away.
            for (auto it = last.cbegin(); it != last.cend(); ++it)
                if (ConfigText::readText(it.key()) != it->second)
                    result.problem = u"moved"_s;
            if (result.problem.isEmpty())
                for (auto it = last.cbegin(); it != last.cend(); ++it)
                    if (it->first.isNull() ? !QFile::remove(it.key()) : !ConfigText::writeText(it.key(), it->first))
                        result.problem = u"locked"_s;
        } else if (wish.rule >= 0 && !same(look(niri, {}, {}).rules.value(wish.rule).toMap(), wish.expected))
            result.problem = u"moved"_s; // the files changed: this place now has another rule
        else if (wish.job)
            result.problem = work(niri, ConfigText::root(niri), wish.job, &result.files);
        result.state = look(niri, settings, rules);
        if (result.problem.isEmpty() && wish.kept && !wish.kept(result.state)) {
            putBack(&result.files);
            result.problem = u"other"_s;
            result.state = look(niri, settings, rules);
        }
        if (result.problem.isEmpty() && result.state.failed)
            result.problem = u"broken"_s;
        return result;
    }));
}

void Compositor::finish(const Result &result)
{
    m_busy = false;
    if (!result.files.isEmpty()) {
        m_history << result.files;
        if (m_history.size() > historySize)
            m_history.removeFirst();
    }
    m_problem = result.problem;
    // The next change is on its way: its value is already shown.
    if (m_wishes.isEmpty())
        m_state = result.state;
    emit changed();
    next();
}

void Compositor::undo()
{
    if (m_history.isEmpty() || m_busy)
        return;
    m_wishes.enqueue({ {}, {}, true });
    next();
}

void Compositor::set(const QString &id, const QVariant &value)
{
    setAll({ { id, value } });
}

// Several settings in one change, so in one step of "undo".
void Compositor::setAll(const QVariantMap &values)
{
    QList<std::pair<Setting, QVariant>> list;
    for (const Setting &setting : std::as_const(m_settings))
        if (values.contains(setting.id) && m_state.values.value(setting.id) != values[setting.id]) {
            list << std::make_pair(setting, values[setting.id]);
            // Shown now, written right after.
            m_state.values[setting.id] = values[setting.id];
        }
    if (list.isEmpty())
        return;
    emit changed();
    change([list, rules = m_ruleSettings, output = effect(u"output"_s)](CompositorFile &file) {
        for (const auto &[setting, value] : list) {
            file.set(setting, setting.type == "bool"_L1 ? QVariant(value.toBool() != setting.opposite) : value);
            // Steam gives a place to its notifications, but Umbriel only reads the rules.
            if (setting.id == "gameScreen"_L1 && !output.path.isEmpty())
                file.sendToasts(rules, output, value.toString());
        }
    }, [list](const State &state) {
        return std::all_of(list.begin(), list.end(), [&state](const std::pair<Setting, QVariant> &one) {
            const auto &[setting, value] = one;
            const QVariant now = state.values.value(setting.id);
            // A speed is written as a stiffness, a whole number.
            if (setting.type == "int"_L1 || setting.type == "float"_L1)
                return std::abs(now.toDouble() - value.toDouble()) < (setting.kind == "speed"_L1 ? 1 + value.toDouble() * 0.05 : setting.type == "int"_L1 ? 0.6 : 0.001);
            return now.toString() == value.toString();
        });
    });
}

// ---- Looks ---- //

QVariantList Compositor::lookSettings() const
{
    QVariantList list;
    for (const auto page : { "look"_L1, "motion"_L1, "pointer"_L1 })
        for (const QVariant &setting : m_pages.value(page).toList()) {
            const QVariantMap about = setting.toMap();
            const QString id = about[u"id"_s].toString();
            if (about[u"type"_s] != "color"_L1 && id != "cursorTyping"_L1)
                list << about;
        }
    return list;
}

QVariantMap Compositor::look() const
{
    QVariantMap values;
    for (const QVariant &setting : lookSettings())
        if (const QString id = setting.toMap()[u"id"_s].toString(); m_state.values.value(id).isValid())
            values[id] = m_state.values[id];
    return values;
}

QStringList Compositor::wear(const QVariantMap &look, bool foreign)
{
    QStringList missed;
    QVariantMap values;
    QSet<QString> here;
    for (const QVariant &setting : lookSettings()) {
        const QVariantMap about = setting.toMap();
        const QString id = about[u"id"_s].toString();
        const QString type = about[u"type"_s].toString();
        here << id;
        if (!look.contains(id))
            continue;
        QVariant value = look[id];
        const int kind = value.typeId();
        const bool number = kind == QMetaType::Double || kind == QMetaType::Int || kind == QMetaType::LongLong;
        if (type == "bool"_L1 ? kind != QMetaType::Bool : type == "int"_L1 || type == "float"_L1 ? !number : kind != QMetaType::QString && !number) {
            missed << id;
            continue;
        }
        if (number && about.contains(u"from"_s) && foreign)
            value = std::clamp(value.toDouble(), about[u"from"_s].toDouble(), about[u"to"_s].toDouble());
        if (type == "int"_L1)
            value = value.toLongLong();
        if (id == "cursorTheme"_L1 && (value.toString().isEmpty() || value == "default"_L1)) { // no choice at all
            values[id] = m_state.values.value(id).toString().isEmpty() ? value : QVariant(u"default"_s);
            continue;
        }
        if (const QVariantList choices = about[u"choices"_s].toList(); type == "enum"_L1 && !about[u"free"_s].toBool() && value != m_state.values.value(id)
            && std::none_of(choices.begin(), choices.end(), [&](const QVariant &choice) { return choice.toString() == value.toString(); })) {
            missed << id;
            continue;
        }
        values[id] = value;
    }
    for (auto it = look.cbegin(); it != look.cend(); ++it)
        if (!here.contains(it.key()))
            missed << it.key();

    QList<std::pair<Setting, QVariant>> list;
    for (const Setting &setting : std::as_const(m_settings))
        if (values.contains(setting.id) && m_state.values.value(setting.id) != values[setting.id])
            list << std::make_pair(setting, setting.type == "bool"_L1 ? QVariant(values[setting.id].toBool() != setting.opposite) : values[setting.id]);
    if (!list.isEmpty())
        change([list](CompositorFile &file) {
            for (const auto &[setting, value] : list)
                file.set(setting, value);
        });
    return missed;
}

// ---- Rules ---- //

Setting Compositor::effect(const QString &id) const
{
    const auto it = std::find_if(m_ruleSettings.cbegin(), m_ruleSettings.cend(), [&](const Setting &one) { return one.id == id; });
    return it == m_ruleSettings.cend() ? Setting() : *it;
}

void Compositor::addRule(const QStringList &apps, const QString &title, const QVariantMap &effects)
{
    CompositorFile::Effects list;
    for (auto it = effects.cbegin(); it != effects.cend(); ++it)
        if (const Setting setting = effect(it.key()); !setting.path.isEmpty())
            list << qMakePair(setting, it.value());
    if ((apps.isEmpty() && title.isEmpty()) || list.isEmpty())
        return;
    change([apps, title, list](CompositorFile &file) { file.addRule(apps, title, list); });
}

void Compositor::changeRule(int index, const QString &id, const QVariant &value)
{
    const Setting setting = effect(id);
    if (setting.path.isEmpty() || index < 0 || index >= m_state.rules.size())
        return;
    const bool gone = !value.isValid() || value.isNull();
    QVariantMap rule = m_state.rules[index].toMap();
    QVariantMap effects = rule[u"effects"_s].toMap();
    gone ? void(effects.remove(id)) : void(effects[id] = value);
    rule[u"effects"_s] = effects;
    m_state.rules[index] = rule;
    emit changed();
    change(index, [index, setting, value = gone ? QVariant() : value](CompositorFile &file) { file.changeRule(index, { { setting, value } }); });
}

void Compositor::matchRule(int index, const QStringList &apps, const QString &title)
{
    if (index < 0 || index >= m_state.rules.size())
        return;
    QVariantMap rule = m_state.rules[index].toMap();
    // A rule without conditions would be for all the windows.
    if (apps.isEmpty() && title.isEmpty() && rule[u"other"_s].toStringList().isEmpty())
        return;
    change(index, [index, apps, title](CompositorFile &file) { file.matchRule(index, apps, title); });
    rule[u"apps"_s] = apps;
    rule[u"titles"_s] = title.isEmpty() ? QStringList() : QStringList { title };
    m_state.rules[index] = rule;
}

void Compositor::removeRule(int index)
{
    change(index, [index](CompositorFile &file) { file.removeRule(index); });
}

// One rule for all the applications of the family, even the ones that do not exist yet.
// The names of the pictures stay. The shortcuts of DMS take their folder from their command.
void Compositor::saveShotsIn(const QString &folder)
{
    QString place = QUrl(folder).toLocalFile();
    const auto path = std::find_if(m_settings.cbegin(), m_settings.cend(), [](const Setting &setting) { return setting.id == "shotPath"_L1; });
    if (place.isEmpty() || path == m_settings.cend())
        return;
    while (place.size() > 1 && place.endsWith(u'/'))
        place.chop(1);
    const QString old = m_state.values.value(path->id).toString();
    const QString name = old.contains(u'/') ? old.section(u'/', -1) : QString();
    const QString home = QDir::homePath() + u'/';
    QString shown = place.startsWith(home) ? u"~/"_s + place.sliced(home.size()) : place;
    shown.replace(u'%', u"%%"_s); // the date is written with this sign
    shown += (shown.endsWith(u'/') ? u""_s : u"/"_s) + (name.isEmpty() ? u"Screenshot from %Y-%m-%d %H-%M-%S.png"_s : name);
    const QString word = u'\'' + QString(place).replace(u'\'', u"'\\''"_s) + u'\'';
    change([setting = *path, shown, word](CompositorFile &file) {
        file.set(setting, shown);
        static const QRegularExpression dms(u"^dms\\s+screenshot(\\s|$)"_s);
        static const QRegularExpression given(u"\\s+(--dir|-d)(\\s+|=)('([^']|'\\\\'')*'|\"[^\"]*\"|\\S+)"_s);
        for (const CompositorFile::Shortcut &shortcut : file.shortcuts())
            if (shortcut.command && dms.match(shortcut.action).hasMatch())
                file.setShortcut(shortcut.keys, QString(shortcut.action).remove(given) + u" --dir "_s + word, true);
    });
}

void Compositor::blurUs()
{
    if (const Setting blur = effect(u"blur"_s); !blur.path.isEmpty())
        change([blur](CompositorFile &file) { file.addRule({ u"^nihility-[a-z]+$"_s }, {}, { { blur, true } }); });
}

bool Compositor::blurred() const
{
    return std::all_of(Suite::members.begin(), Suite::members.end(), [this](const Member &member) { return blurs(member.id); });
}

bool Compositor::blurs(const QString &app) const
{
    bool blurred = false;
    for (const QVariant &value : m_state.rules) {
        const QVariantMap rule = value.toMap();
        const QVariant blur = rule[u"effects"_s].toMap().value(u"blur"_s);
        const QStringList apps = rule[u"apps"_s].toStringList();
        const bool ours = apps.isEmpty() ? rule[u"titles"_s].toStringList().isEmpty() && rule[u"other"_s].toStringList().isEmpty()
                                         : std::any_of(apps.begin(), apps.end(), [&](const QString &one) { return QRegularExpression(one).match(app).hasMatch(); });
        if (blur.isValid() && ours)
            blurred = blur.toBool();
    }
    return blurred;
}

// The windows of an application have the name of its menu entry, or the one that this entry gives.
QString Compositor::expression(const QStringList &names)
{
    // Only the signs that mean something: the file stays easy to read.
    static const QRegularExpression special(u"([\\\\^$.|?*+()\\[\\]{}])"_s);
    QStringList list = names;
    list.removeAll(QString());
    list.removeDuplicates();
    for (QString &name : list)
        name.replace(special, u"\\\\1"_s);
    return list.isEmpty() ? QString() : list.size() == 1 ? u'^' + list.first() + u'$' : u"^("_s + list.join(u'|') + u")$"_s;
}

QString Compositor::containing(const QString &text)
{
    const QString all = expression({ text });
    return all.sliced(all.isEmpty() ? 0 : 1).chopped(all.isEmpty() ? 0 : 1);
}

bool Compositor::runnable(const QString &command)
{
    return canRun(command);
}

QString Compositor::plain(const QString &expression)
{
    QString text = expression;
    if (text.startsWith(u'^'))
        text.removeFirst();
    if (text.endsWith(u'$') && !text.endsWith("\\$"_L1))
        text.chop(1);
    static const QRegularExpression escaped(u"\\\\([^A-Za-z0-9])"_s);
    return text.replace(escaped, u"\\1"_s);
}

// Who an expression is about: "name", "icon", and "known" when the menu has it.
QVariantMap Compositor::who(const QString &expression)
{
    if (const auto it = m_who.constFind(expression); it != m_who.cend())
        return *it;
    QVariantMap found { { u"known"_s, false } };
    const QRegularExpression pattern(expression, QRegularExpression::CaseInsensitiveOption);
    QStringList names;
    for (const QVariant &value : std::as_const(m_apps)) {
        const QVariantMap app = value.toMap();
        const QString other = app[u"class"_s].toString();
        if (!pattern.isValid() || !(pattern.match(app[u"id"_s].toString()).hasMatch() || (!other.isEmpty() && pattern.match(other).hasMatch())))
            continue;
        if (names.isEmpty())
            found[u"icon"_s] = app[u"icon"_s];
        if (const QString name = app[u"name"_s].toString(); !names.contains(name))
            names << name;
    }
    // With too many, it is not about one of them.
    found[u"known"_s] = !names.isEmpty() && names.size() <= 6;
    if (names.size() > 3)
        names = names.first(3) << u"…"_s;
    if (found[u"known"_s].toBool())
        found[u"name"_s] = names.join(u", "_s);
    else {
        // The end of its name: "^org\\.kde\\.(dolphin|kate)$" is "Dolphin, kate".
        QString text = plain(expression);
        if (text.startsWith(u'(') && text.indexOf(u')') == text.size() - 1)
            text = text.sliced(1).chopped(1);
        QStringList parts = text.split(u'|');
        static const QRegularExpression simple(u"^[\\w. -]+$"_s);
        const bool easy = std::all_of(parts.begin(), parts.end(), [](const QString &part) { return simple.match(part).hasMatch(); });
        if (easy)
            for (QString &part : parts) {
                const QString id = part;
                part = part.section(u'.', part.endsWith(".exe"_L1) ? 0 : -1).chopped(part.endsWith(".exe"_L1) ? 4 : 0).replace(u'_', u' ').replace(u'-', u' ');
                if (part.isEmpty())
                    part = id;
                part[0] = part[0].toUpper();
            }
        found[u"name"_s] = easy ? parts.join(u", "_s) : plain(expression);
        found[u"icon"_s] = AppIcons::known(plain(expression));
    }
    return *m_who.insert(expression, found);
}

// ---- Session ---- //

void Compositor::addStartup(const QString &command)
{
    if (!command.trimmed().isEmpty() && !m_state.startup.contains(command.trimmed()))
        change([command = command.trimmed()](CompositorFile &file) { file.addStartup(command); });
}

void Compositor::removeStartup(int index)
{
    // By its text: the list may have moved since.
    const QString command = m_state.startup.value(index);
    change([command](CompositorFile &file) {
        if (const qsizetype place = file.startup().indexOf(command); place >= 0)
            file.removeStartup(int(place));
    });
}

void Compositor::setEnvironment(const QString &name, const QString &value)
{
    static const QRegularExpression right(u"^[A-Za-z_][A-Za-z0-9_]*$"_s);
    if (right.match(name).hasMatch())
        change([name, value](CompositorFile &file) { file.setEnvironment(name, value.isNull() ? u""_s : value); });
}

void Compositor::removeEnvironment(const QString &name)
{
    change([name](CompositorFile &file) { file.setEnvironment(name, QString()); });
}

// ---- Shortcuts ---- //

void Compositor::setShortcut(const QString &old, const QString &keys, const QString &action, bool command)
{
    if (keys.isEmpty() || action.trimmed().isEmpty())
        return;
    change([old, keys, action = action.trimmed(), command](CompositorFile &file) {
        file.setShortcut(keys, action, command);
        if (!old.isEmpty() && CompositorFile::chord(old) != CompositorFile::chord(keys))
            file.removeShortcut(old);
    });
}

void Compositor::removeShortcut(const QString &keys)
{
    change([keys](CompositorFile &file) { file.removeShortcut(keys); });
}

QString Compositor::taken(const QString &keys) const
{
    for (const QVariant &shortcut : m_state.shortcuts)
        if (CompositorFile::chord(shortcut.toMap()[u"keys"_s].toString()) == CompositorFile::chord(keys))
            return shortcut.toMap()[u"keys"_s].toString();
    return {};
}
