#include "gaming.h"

#include "configtext.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>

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
        m_groups = QJsonDocument::fromJson(list.readAll()).array().toVariantList();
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

QVariantMap Gaming::read(const QString &text)
{
    QVariantMap variables;
    QString part;
    for (const QString &line : text.split(u'\n')) {
        if (const QString name = section(line); !name.isEmpty())
            part = name;
        else if (const QString key = variable(line); part == "global"_L1 && !key.isEmpty())
            variables[key] = line.mid(line.indexOf(u'=') + 1).trimmed();
    }
    return variables;
}

QString Gaming::edit(const QString &text, const QVariantMap &variables)
{
    QStringList lines = text.split(u'\n');
    QVariantMap left = variables;
    QString part;
    qsizetype end = -1; // after the last line of [global] that says something
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString name = section(lines[i]);
        if (!name.isEmpty())
            part = name;
        if (part != "global"_L1)
            continue;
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
        lines << u"[global]"_s;
        end = lines.size();
        lines << QString();
    }
    for (const QString &line : std::as_const(added))
        lines.insert(end++, line);
    return lines.join(u'\n');
}

void Gaming::refresh()
{
    const QVariantMap everywhere = read(ConfigText::readText(file()));
    const bool writable = ConfigText::writable(file());
    if (everywhere == m_everywhere && writable == m_writable)
        return;
    m_everywhere = everywhere;
    m_writable = writable;
    emit changed();
}

void Gaming::set(const QVariantMap &variables)
{
    // Nothing that would add a line of its own.
    static const QRegularExpression name(u"^[A-Za-z_][A-Za-z0-9_]*$"_s);
    for (auto it = variables.cbegin(); it != variables.cend(); ++it)
        if (!name.match(it.key()).hasMatch() || it.value().toString().contains(QRegularExpression(u"[\\r\\n]"_s)))
            return;
    const QString path = file();
    m_failed = !ConfigText::writable(path) || !QDir().mkpath(QFileInfo(path).path()) || !ConfigText::writeText(path, edit(ConfigText::readText(path), variables));
    m_everywhere = read(ConfigText::readText(path));
    m_writable = ConfigText::writable(path);
    emit changed();
}

void Gaming::copy(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}
