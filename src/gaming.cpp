#include "gaming.h"

#include "configtext.h"
#include "protons.h"
#include "shaders.h"
#include "desktop.h"

#include <QClipboard>
#include <QCollator>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThreadPool>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// The name between the brackets of a line, or nothing.
QString section(const QString &line)
{
    const QString text = line.trimmed();
    return text.startsWith(u'[') && text.contains(u']') ? text.mid(1, text.indexOf(u']') - 1) : QString();
}

// The variable of a line, or nothing for a comment.
QString variable(const QString &line)
{
    static const QRegularExpression shape(u"^([A-Za-z_][A-Za-z0-9_]*)\\s*="_s);
    return shape.match(line).captured(1);
}

uint number(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromLatin1(file.readAll()).trimmed().toUInt(nullptr, 16) : 0;
}

// The best card of this computer: a processor often has a small one of its own.
QString findCard()
{
    static const QStringList order { u"rtx"_s, u"rx9000"_s, u"rx7000"_s, u"rx6000"_s, u"arc"_s, u"gtx"_s, u"amd"_s, u"intel"_s };
    QString best;
    const QString folder = u"/sys/class/drm/"_s;
    for (const QString &name : QDir(folder).entryList({ u"card?"_s, u"card??"_s }, QDir::Dirs)) {
        const QString found = Gaming::card(number(folder + name + u"/device/vendor"_s), number(folder + name + u"/device/device"_s));
        if (!found.isEmpty() && (best.isEmpty() || order.indexOf(found) < order.indexOf(best)))
            best = found;
    }
    return best;
}

} // namespace

Gaming::Gaming(QObject *parent)
    : QObject(parent)
    , m_card(qEnvironmentVariable("NIHILITY_CENTER_CARD", findCard()))
{
    QFile list(u":/qt/qml/NihilityCenter/data/variables.json"_s);
    if (list.open(QIODevice::ReadOnly))
        for (const QJsonValue &value : QJsonDocument::fromJson(list.readAll()).array()) {
            QVariantMap group = value.toVariant().toMap();
            QVariantList items = group[u"items"_s].toList();
            // nvidia-offload: only computers with two cards have it.
            items.removeIf([](const QVariant &item) { const QString program = item.toMap()[u"program"_s].toString(); return !program.isEmpty() && QStandardPaths::findExecutable(program).isEmpty(); });
            group[u"items"_s] = items;
            m_groups << group;
        }
    refresh();
}

QString Gaming::card(uint vendor, uint device)
{
    const auto within = [device](uint from, uint to) { return device >= from && device <= to; };
    if (vendor == 0x10de)
        return device >= 0x2200 || within(0x1e00, 0x1f7f) ? u"rtx"_s : u"gtx"_s;
    if (vendor == 0x1002)
        return within(0x7540, 0x75bf) ? u"rx9000"_s
            : within(0x7440, 0x749f)  ? u"rx7000"_s
            : within(0x73a0, 0x73ff) || within(0x7420, 0x743f) ? u"rx6000"_s
                                                               : u"amd"_s;
    if (vendor == 0x8086)
        return within(0x5690, 0x56bf) || within(0xe200, 0xe2ff) ? u"arc"_s : u"intel"_s;
    return {};
}

// ---- Every game ---- //

QString Gaming::file()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/proton/config.ini"_s;
}

QVariantMap Gaming::read(const QString &text, const QString &wanted)
{
    QVariantMap variables;
    QString part;
    for (const QString &line : text.split(u'\n')) {
        if (const QString name = section(line); !name.isEmpty())
            part = name;
        else if (const QString key = variable(line); part == wanted && !key.isEmpty())
            variables[key] = line.mid(line.indexOf(u'=') + 1).trimmed();
    }
    return variables;
}

QString Gaming::edit(const QString &text, const QVariantMap &variables, const QString &wanted)
{
    QStringList lines = text.split(u'\n');
    QVariantMap left = variables;
    QString part;
    qsizetype end = -1; // after the last line of this part that says something
    qsizetype title = -1;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString name = section(lines[i]);
        if (!name.isEmpty())
            part = name;
        if (part != wanted)
            continue;
        if (!name.isEmpty())
            title = i;
        if (const QString key = variable(lines[i]); name.isEmpty() && variables.contains(key)) {
            const QString value = left.take(key).toString();
            if (value.isEmpty()) { // taken out, or written twice
                lines.removeAt(i--);
                continue;
            }
            lines[i] = key + u" = "_s + value;
        }
        if (!lines[i].trimmed().isEmpty())
            end = i + 1;
    }
    QStringList added;
    for (auto it = left.cbegin(); it != left.cend(); ++it)
        if (!it.value().toString().isEmpty())
            added << it.key() + u" = "_s + it.value().toString();
    if (!added.isEmpty() && end < 0) {
        while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
            lines.removeLast();
        if (!lines.isEmpty())
            lines << QString();
        lines << u'[' + wanted + u']';
        end = lines.size();
        lines << QString();
    }
    for (const QString &line : std::as_const(added))
        lines.insert(end++, line);
    // A game without settings anymore leaves nothing behind.
    if (wanted != "global"_L1 && added.isEmpty() && title >= 0 && end == title + 1) {
        lines.removeAt(title);
        while (title > 0 && title <= lines.size() && lines[title - 1].isEmpty() && (title == lines.size() || lines[title].isEmpty()))
            lines.removeAt(--title);
    }
    return lines.join(u'\n');
}

void Gaming::reload()
{
    m_text = ConfigText::readText(file());
    m_everywhere = read(m_text);
    m_writable = ConfigText::writable(file());
}

void Gaming::refresh()
{
    const QString text = m_text;
    const bool writable = m_writable;
    reload();
    if (text != m_text || writable != m_writable)
        emit changed();
}

void Gaming::set(const QVariantMap &variables)
{
    write(u"global"_s, variables);
}

void Gaming::write(const QString &part, const QVariantMap &variables)
{
    // Nothing that would add a line of its own.
    static const QRegularExpression name(u"^[A-Za-z_][A-Za-z0-9_]*$"_s);
    for (auto it = variables.cbegin(); it != variables.cend(); ++it)
        if (!name.match(it.key()).hasMatch() || it.value().toString().contains(QRegularExpression(u"[\\r\\n]"_s)))
            return;
    const QString path = file();
    m_failed = !ConfigText::writable(path) || !QDir().mkpath(QFileInfo(path).path()) || !ConfigText::writeText(path, edit(ConfigText::readText(path), variables, part));
    reload();
    emit changed();
}

// ---- One game ---- //

QString Gaming::banner(const QString &steam, const QString &id)
{
    QStringList places;
    for (const QString &person : QDir(steam + u"/userdata"_s).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        for (const auto end : { ".png"_L1, ".jpg"_L1 })
            places << steam + u"/userdata/"_s + person + u"/config/grid/"_s + id + end;
    const QString cache = steam + u"/appcache/librarycache/"_s;
    const QStringList deeper = QDir(cache + id).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const auto name : { "header.jpg"_L1, "library_header.jpg"_L1, "library_hero.jpg"_L1 }) {
        places << cache + id + u'/' + name;
        for (const QString &folder : deeper)
            places << cache + id + u'/' + folder + u'/' + name;
        places << cache + id + u'_' + name; // before 2025
    }
    for (const QString &place : std::as_const(places))
        if (QFileInfo(place).isFile())
            return QUrl::fromLocalFile(place).toString();
    return {};
}

void Gaming::setGame(const QString &id, const QVariantMap &variables)
{
    static const QRegularExpression number(u"^[1-9]\\d*$"_s);
    if (number.match(id).hasMatch())
        write(u"steam:"_s + id, variables);
}

QVariantList Gaming::games() const
{
    QVariantList list = m_games;
    for (QVariant &one : list) {
        QVariantMap game = one.toMap();
        game[u"variables"_s] = read(m_text, u"steam:"_s + game[u"id"_s].toString());
        one = game;
    }
    return list;
}

QVariantList Gaming::lookForGames()
{
    const QString steam = Protons::steamFolder();
    // Which Proton each game uses. "0" is the one of all the others.
    QHash<QString, QString> tools;
    const QString settings = ConfigText::readText(steam + u"/config/config.vdf"_s);
    static const QRegularExpression tool(u"\"(\\d+)\"\\s*\\{\\s*\"name\"\\s*\"([^\"]*)\""_s);
    if (const qsizetype start = settings.indexOf("\"CompatToolMapping\""_L1); !steam.isEmpty() && start >= 0)
        for (auto it = tool.globalMatch(settings, start); it.hasNext();) {
            const QRegularExpressionMatch match = it.next();
            tools[match.captured(1)] = match.captured(2);
        }

    QMap<QString, QVariantMap> found;
    QHash<QString, qint64> played; // when, for the last time
    static const QRegularExpression last(u"\"LastPlayed\"\\s*\"(\\d+)\""_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression manifest(u"^appmanifest_([1-9]\\d*)\\.acf$"_s);
    static const QRegularExpression title(u"\"name\"\\s*\"([^\"]*)\""_s);
    static const QRegularExpression notGame(u"^(Proton( |$)|Steam Linux Runtime|Steamworks Common)"_s);
    for (const QString &library : Shaders::libraries())
        for (const QString &file : QDir(library).entryList({ u"appmanifest_*.acf"_s }, QDir::Files)) {
            const QString id = manifest.match(file).captured(1);
            const QString text = ConfigText::readText(library + u'/' + file);
            const QString name = title.match(text).captured(1);
            if (id.isEmpty() || name.isEmpty() || notGame.match(name).hasMatch())
                continue;
            played[id] = last.match(text).captured(1).toLongLong();
            const QString own = tools.value(id);
            found[id] = { { u"id"_s, id }, { u"name"_s, name }, { u"banner"_s, banner(steam, id) }, { u"wineland"_s, (own.isEmpty() ? tools.value(u"0"_s) : own).contains("wineland"_L1, Qt::CaseInsensitive) } };
        }
    QVariantList games;
    for (const QVariantMap &game : std::as_const(found))
        games << game;
    // The ones of these days first, then by name.
    QCollator order;
    order.setNumericMode(true); // "Final Fantasy 7" before "Final Fantasy 10"
    order.setCaseSensitivity(Qt::CaseInsensitive);
    std::ranges::sort(games, [&](const QVariant &one, const QVariant &other) {
        const QVariantMap a = one.toMap();
        const QVariantMap b = other.toMap();
        const qint64 before = played[a[u"id"_s].toString()];
        const qint64 after = played[b[u"id"_s].toString()];
        return before != after ? before > after : order.compare(a[u"name"_s].toString(), b[u"name"_s].toString()) < 0;
    });
    return games;
}

// Aside: a library can be on a disk that sleeps, and takes several seconds to start.
void Gaming::findGames()
{
    if (m_looking)
        return;
    m_looking = true;
    QThreadPool::globalInstance()->start([self = QPointer(this)] {
        const QVariantList games = lookForGames();
        QMetaObject::invokeMethod(qApp, [=] {
            if (!self)
                return;
            self->m_looking = false;
            if (self->m_searched && games == self->m_games)
                return;
            self->m_searched = true;
            self->m_games = games;
            emit self->changed();
        });
    });
}

bool Gaming::play(const QString &id) const
{
    const bool known = std::ranges::any_of(m_games, [&](const QVariant &game) { return game.toMap()[u"id"_s] == id; });
    return known && launchLine({ u"steam"_s, u"steam://rungameid/"_s + id });
}

// ---- Performance ---- //

namespace {
QString choice()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/nihilityos/performance"_s;
}
} // namespace

QString Gaming::performance() const
{
    if (!QFile::exists(qEnvironmentVariable("NIHILITY_CENTER_PERFORMANCE", u"/etc/systemd/user/game-performance.service"_s)))
        return {};
    return ConfigText::readText(choice()).trimmed() == "game"_L1 ? u"game"_s : u"always"_s;
}

void Gaming::setPerformance(const QString &when)
{
    const QString file = choice();
    m_failed = when == "game"_L1 ? !QDir().mkpath(QFileInfo(file).path()) || !ConfigText::writeText(file, u"game\n"_s) : QFile::exists(file) && !QFile::remove(file);
    emit changed();
}

void Gaming::copy(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}
