#include "permissions.h"
#include "store.h"

#include <QProcess>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// One line of the [Context] part, like "filesystems=home;xdg-download:ro;".
QStringList values(const QString &text, const QString &name)
{
    bool context = false;
    for (const QString &line : text.split(u'\n')) {
        if (line.startsWith(u'['))
            context = line.trimmed() == "[Context]"_L1;
        else if (context && line.section(u'=', 0, 0).trimmed() == name)
            return line.section(u'=', 1).trimmed().split(u';', Qt::SkipEmptyParts);
    }
    return {};
}

// "xdg-download:ro" is the folder "xdg-download", "!home" is a refusal.
QString folder(const QString &value)
{
    static const QStringList modes { u":ro"_s, u":rw"_s, u":create"_s, u":reset"_s };
    QString name = value.startsWith(u'!') ? value.mid(1) : value;
    for (const QString &mode : modes)
        if (name.endsWith(mode))
            name.chop(mode.size());
    return name;
}

} // namespace

QVariantList Permissions::list(const QString &original, const QString &current)
{
    const QStringList wanted = values(original, u"filesystems"_s);
    const QStringList allowed = values(current, u"filesystems"_s);
    QStringList names;
    for (const QString &value : wanted + allowed)
        if (const QString name = folder(value); !names.contains(name))
            names << name;
    names.sort();
    // The two that count the most come first, even when the application does not ask for them.
    for (const QString &name : { u"home"_s, u"host"_s }) {
        names.removeAll(name);
        names.prepend(name);
    }
    QVariantList items;
    for (const QString &name : std::as_const(names)) {
        const auto same = [&](const QString &value) { return !value.startsWith(u'!') && folder(value) == name; };
        const auto now = std::find_if(allowed.begin(), allowed.end(), same);
        const auto before = std::find_if(wanted.begin(), wanted.end(), same);
        // "read only" comes back with the folder.
        const QString value = now != allowed.end() ? *now : before != wanted.end() ? *before : name;
        items << QVariantMap { { u"kind"_s, u"files"_s }, { u"name"_s, name }, { u"value"_s, value }, { u"on"_s, now != allowed.end() } };
    }
    items << QVariantMap { { u"kind"_s, u"devices"_s }, { u"name"_s, u"all"_s }, { u"value"_s, u"all"_s },
        { u"on"_s, values(current, u"devices"_s).contains(u"all"_s) } };
    items << QVariantMap { { u"kind"_s, u"sound"_s }, { u"name"_s, u"pulseaudio"_s }, { u"value"_s, u"pulseaudio"_s },
        { u"on"_s, values(current, u"sockets"_s).contains(u"pulseaudio"_s) } };
    return items;
}

void Permissions::read(const QString &id)
{
    if (id != m_id) {
        m_id = id;
        m_items.clear();
        m_failed = false;
        emit changed();
    }
    const int turn = ++m_turn;
    if (!Store::validKey(u"flathub:"_s + id))
        return;
    run({ u"info"_s, u"--show-metadata"_s, id }, [this, id, turn](int code, const QString &original) {
        if (turn != m_turn)
            return;
        if (code != 0) {
            m_items.clear();
            emit changed();
            return;
        }
        run({ u"info"_s, u"--show-permissions"_s, id }, [this, turn, original](int code, const QString &current) {
            if (turn != m_turn)
                return;
            m_items = code == 0 ? list(original, current) : QVariantList();
            emit changed();
        });
    });
}

void Permissions::set(const QString &kind, const QString &name, bool on)
{
    for (const QVariant &one : std::as_const(m_items)) {
        const QVariantMap item = one.toMap();
        if (item[u"kind"_s] != kind || item[u"name"_s] != name)
            continue;
        const QString option = kind == "files"_L1 ? u"filesystem="_s : kind == "devices"_L1 ? u"device="_s : u"socket="_s;
        run({ u"override"_s, u"--user"_s, (on ? u"--"_s : u"--no"_s) + option + (on ? item[u"value"_s].toString() : name), m_id },
            [this, id = m_id](int code, const QString &) {
                if (id != m_id)
                    return;
                m_failed = code != 0;
                read(id);
            });
        return;
    }
}

void Permissions::run(const QStringList &arguments, const std::function<void(int, const QString &)> &done)
{
    auto *process = new QProcess(this);
    process->setStandardInputFile(QProcess::nullDevice());
    connect(process, &QProcess::finished, this, [process, done](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        done(status == QProcess::NormalExit ? code : 1, QString::fromUtf8(process->readAllStandardOutput()));
    });
    connect(process, &QProcess::errorOccurred, this, [process, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        done(127, {});
    });
    process->start(u"flatpak"_s, arguments);
}
