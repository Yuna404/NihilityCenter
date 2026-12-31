#include "screens.h"

#include "screenfile.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtConcurrentRun>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {

constexpr int trySeconds = 15;

QByteArray line(const QJsonValue &value)
{
    // A list around it: a word alone is not a document for Qt.
    const QByteArray text = QJsonDocument(QJsonArray { value }).toJson(QJsonDocument::Compact);
    return text.mid(1, text.size() - 2) + '\n';
}

QByteArray command(const QString &name, const QStringList &arguments = {})
{
    QJsonObject request { { u"cmd"_s, name } };
    if (!arguments.isEmpty())
        request[u"args"_s] = QJsonArray::fromStringList(arguments);
    return line(request);
}

QString key(const QString &section, const QString &setting)
{
    return u"output."_s + ScreenFile::umbrielKey(section) + u'.' + setting;
}

bool turned(const QString &transform)
{
    return transform.endsWith("90"_L1) || transform.endsWith("270"_L1);
}

// Two screens that share a piece of a side.
bool touch(const QRect &one, const QRect &other)
{
    const bool sideways = (one.x() + one.width() == other.x() || other.x() + other.width() == one.x())
        && one.y() < other.y() + other.height() && other.y() < one.y() + one.height();
    const bool stacked = (one.y() + one.height() == other.y() || other.y() + other.height() == one.y())
        && one.x() < other.x() + other.width() && other.x() < one.x() + one.width();
    return sideways || stacked;
}

// The closest free place against another screen. Sides and middles that are almost aligned become aligned.
QPoint closest(const QPoint &wanted, const QSize &size, const QList<QRect> &others)
{
    if (others.isEmpty())
        return { 0, 0 };
    const auto along = [](int wish, int length, int from, int room) {
        const int held = std::min(length, room) / 4;
        const int value = std::clamp(wish, from - length + held, from + room - held);
        for (const int line : { from, from + room - length, from + (room - length) / 2 })
            if (std::abs(value - line) < 120)
                return line;
        return value;
    };
    QPoint best;
    double distance = -1;
    int right = others.first().x();
    for (const QRect &other : others) {
        right = std::max(right, other.x() + other.width());
        const int x = along(wanted.x(), size.width(), other.x(), other.width());
        const int y = along(wanted.y(), size.height(), other.y(), other.height());
        for (const QPoint &point : { QPoint(other.x() + other.width(), y), QPoint(other.x() - size.width(), y),
                 QPoint(x, other.y() + other.height()), QPoint(x, other.y() - size.height()) }) {
            const QRect area(point, size);
            if (std::any_of(others.begin(), others.end(), [&](const QRect &one) { return one.intersects(area); }))
                continue;
            const double far = std::hypot(point.x() - wanted.x(), point.y() - wanted.y());
            if (distance < 0 || far < distance) {
                distance = far;
                best = point;
            }
        }
    }
    return distance < 0 ? QPoint(right, others.first().y()) : best;
}

Screen *find(QList<Screen> &screens, const QString &name)
{
    const auto it = std::find_if(screens.begin(), screens.end(), [&](const Screen &one) { return one.name == name; });
    return it == screens.end() ? nullptr : &*it;
}

QString readText(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// Through the links, so the dotfiles stay where they are.
bool writeText(const QString &path, const QString &text)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) >= 0 && file.commit();
}

} // namespace

QString Screen::Mode::text() const
{
    return u"%1x%2@%3"_s.arg(width).arg(height).arg(refresh / 1000.0, 0, 'f', 3);
}

QSize Screen::size() const
{
    // Rounded up: a hole of one pixel is nothing, an overlap would make the compositor place the screen by itself.
    const QSize full(int(std::ceil(mode.width / scale - 0.001)), int(std::ceil(mode.height / scale - 0.001)));
    return turned(transform) ? full.transposed() : full;
}

Screens::Screens(QObject *parent)
    : QObject(parent)
{
    // The names can stay in the environment after another session: only a compositor that answers counts.
    QList<QPair<QString, QString>> choices { { u"Niri"_s, qEnvironmentVariable("NIRI_SOCKET") }, { u"Umbriel"_s, qEnvironmentVariable("UMBRIEL_SOCKET") } };
    if (choices[1].second.isEmpty() && qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("umbriel"_L1, Qt::CaseInsensitive))
        choices[1].second = qEnvironmentVariable("XDG_RUNTIME_DIR") + u"/umbriel-"_s + qEnvironmentVariable("WAYLAND_DISPLAY") + u".sock"_s;
    if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("umbriel"_L1, Qt::CaseInsensitive))
        choices.swapItemsAt(0, 1);
    for (const auto &[name, socket] : std::as_const(choices)) {
        QLocalSocket test;
        if (socket.isEmpty())
            continue;
        test.connectToServer(socket);
        if (test.waitForConnected(300)) {
            m_compositor = name;
            m_socket = socket;
            break;
        }
    }

    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (--m_seconds <= 0)
            undo();
        else
            emit changed();
    });
}

Screens::~Screens()
{
    cancel();
}

// ---- Compositor ---- //

Screens::Replies Screens::talk(const QString &path, const QList<QByteArray> &requests)
{
    Replies replies;
    for (const QByteArray &request : requests) {
        QJsonValue reply(QJsonValue::Undefined);
        QLocalSocket socket;
        socket.connectToServer(path);
        if (socket.waitForConnected(1000)) {
            socket.write(request);
            QByteArray answer;
            while (!answer.contains('\n') && socket.waitForReadyRead(10000))
                answer += socket.readAll();
            const QJsonObject object = QJsonDocument::fromJson(answer).object();
            // Umbriel answers null when there is nothing to say.
            for (const auto &word : { "Ok"_L1, "ok"_L1 })
                if (object.contains(word))
                    reply = object[word];
            if (reply.isUndefined())
                qWarning().noquote() << "Screens:" << request.trimmed() << "->" << (answer.isEmpty() ? "no answer" : answer.trimmed());
        }
        replies << reply;
    }
    return replies;
}

void Screens::ask(const QList<QByteArray> &requests, const std::function<void(const Replies &)> &answer)
{
    const int number = ++m_asked;
    auto *watcher = new QFutureWatcher<Replies>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, number, answer] {
        watcher->deleteLater();
        if (number == m_asked)
            answer(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(&Screens::talk, m_socket, requests));
}

QByteArray Screens::question() const
{
    return niri() ? line(u"Outputs"_s) : command(u"outputs"_s);
}

QList<Screen> Screens::read(const Replies &replies) const
{
    QList<Screen> list;
    const auto add = [&](Screen screen, const QString &make, const QString &model, const QString &serial, double width, double height) {
        const auto known = [](const QString &text) { return text.isEmpty() ? u"Unknown"_s : text; };
        screen.names = { screen.name };
        if (!(make + model + serial).isEmpty())
            screen.names << known(make) + u' ' + known(model) + u' ' + known(serial);
        // Many models already begin with the name of the maker.
        screen.title = (model.startsWith(make, Qt::CaseInsensitive) ? model : make + u' ' + model).trimmed();
        if (screen.title.isEmpty() || make == "Unknown"_L1)
            screen.title = model.isEmpty() || model == "Unknown"_L1 ? screen.name : model;
        screen.inches = std::hypot(width, height) / 25.4;
        if (screen.mode.width == 0 && !screen.modes.isEmpty()) {
            const auto best = std::find_if(screen.modes.cbegin(), screen.modes.cend(), [](const Screen::Mode &mode) { return mode.preferred; });
            screen.mode = best == screen.modes.cend() ? screen.modes.first() : *best;
        }
        if (screen.scale <= 0)
            screen.scale = 1;
        if (screen.mode.width > 0)
            list << screen;
    };

    if (niri()) {
        const QJsonObject outputs = replies.value(0)["Outputs"_L1].toObject();
        for (const QJsonValue &value : outputs) {
            Screen screen;
            screen.name = value["name"_L1].toString();
            for (const QJsonValue &mode : value["modes"_L1].toArray())
                screen.modes << Screen::Mode { mode["width"_L1].toInt(), mode["height"_L1].toInt(), mode["refresh_rate"_L1].toInt(), mode["is_preferred"_L1].toBool() };
            const QJsonValue current = value["current_mode"_L1];
            screen.enabled = value["logical"_L1].isObject();
            if (screen.enabled && current.isDouble())
                screen.mode = screen.modes.value(current.toInt());
            if (screen.enabled) {
                const QJsonValue logical = value["logical"_L1];
                screen.position = { logical["x"_L1].toInt(), logical["y"_L1].toInt() };
                screen.scale = logical["scale"_L1].toDouble(1);
                // "Flipped90" in the answers, "flipped-90" in the file.
                screen.transform = logical["transform"_L1].toString().toLower();
                if (screen.transform.size() > 7 && screen.transform.startsWith("flipped"_L1))
                    screen.transform.insert(7, u'-');
            }
            const QString make = value["make"_L1].toString();
            const QString model = value["model"_L1].toString();
            const QJsonArray physical = value["physical_size"_L1].toArray();
            const bool nameless = make == "Unknown"_L1 && model == "Unknown"_L1 && value["serial"_L1].toString().isEmpty();
            if (value["vrr_supported"_L1].toBool())
                screen.vrr = value["vrr_enabled"_L1].toBool() ? u"on"_s : u"off"_s;
            add(screen, nameless ? QString() : make, nameless ? QString() : model, value["serial"_L1].toString(), physical.at(0).toDouble(), physical.at(1).toDouble());
            // A monitor that waits for a game does not run it now.
            if (!list.isEmpty() && list.last().name == screen.name && !screen.vrr.isEmpty()) {
                const ScreenFile::Place place = ScreenFile::findNiri(root(), list.last().names);
                if (!place.section.isEmpty() && ScreenFile::niriVrr(readText(place.file), place.section) == "demand"_L1)
                    list.last().vrr = u"demand"_s;
            }
        }
    } else {
        const QJsonObject rules = replies.value(1)["effective"_L1]["output"_L1].toObject();
        for (const QJsonValue &value : replies.value(0).toArray()) {
            Screen screen;
            screen.name = value["name"_L1].toString();
            screen.enabled = value["enabled"_L1].toBool();
            for (const QJsonValue &one : value["modes"_L1].toArray()) {
                const Screen::Mode mode { one["width"_L1].toInt(), one["height"_L1].toInt(), one["refresh_mhz"_L1].toInt(), one["preferred"_L1].toBool() };
                screen.modes << mode;
                if (one["current"_L1].toBool())
                    screen.mode = mode;
            }
            screen.position = { value["position"_L1]["x"_L1].toInt(), value["position"_L1]["y"_L1].toInt() };
            screen.scale = value["scale"_L1].toDouble(1);
            screen.transform = value["transform"_L1].toString();
            // Its policies are in the configuration. The section of the monitor wins over the one of the port.
            QJsonObject rule;
            for (const QString &name : { value["name"_L1].toString(), value["config_name"_L1].toString() })
                for (auto it = rules.begin(); it != rules.end(); ++it)
                    if (!name.isEmpty() && it.key().compare(name, Qt::CaseInsensitive) == 0)
                        rule = it->toObject();
            if (value["adaptive_sync"_L1].isBool())
                screen.vrr = rule["vrr"_L1].toString(u"disabled"_s);
            screen.hdr = rule["hdr"_L1].toString(u"off"_s);
            const QJsonValue physical = value["physical_size"_L1];
            add(screen, value["make"_L1].toString(), value["model"_L1].toString(), value["serial"_L1].toString(), physical["width_mm"_L1].toDouble(), physical["height_mm"_L1].toDouble());
        }
    }
    std::sort(list.begin(), list.end(), [](const Screen &one, const Screen &other) { return one.name < other.name; });
    return list;
}

void Screens::refresh()
{
    if (!available() || m_state != "idle"_L1 || m_reading)
        return;
    m_reading = true;
    QList<QByteArray> requests { question() };
    if (!niri())
        requests << command(u"config-dump"_s);
    ask(requests, [this](const Replies &replies) {
        m_reading = false;
        if (replies.value(0).isUndefined()) {
            m_problem = u"unreachable"_s;
            emit changed();
            return;
        }
        if (m_problem == "unreachable"_L1)
            m_problem.clear();
        const bool kept = dirty();
        const QList<Screen> old = m_real;
        m_real = read(replies);
        // A monitor that was plugged or unplugged makes the choices out of date.
        const auto names = [](const QList<Screen> &screens) {
            QStringList list;
            for (const Screen &screen : screens)
                list << screen.names.join(u' ');
            return list;
        };
        if (!kept || names(old) != names(m_real))
            m_draft = m_real;
        emit changed();
    });
}

// ---- Choices ---- //

QVariantList Screens::items() const
{
    QVariantList list;
    for (const Screen &screen : m_draft) {
        QStringList resolutions;
        QVariantList refreshes;
        QList<Screen::Mode> modes = screen.modes;
        std::stable_sort(modes.begin(), modes.end(), [](const Screen::Mode &one, const Screen::Mode &other) {
            const qint64 here = qint64(one.width) * one.height;
            const qint64 there = qint64(other.width) * other.height;
            return here != there ? here > there : one.width != other.width ? one.width > other.width : one.refresh > other.refresh;
        });
        for (const Screen::Mode &mode : std::as_const(modes)) {
            if (const QString text = u"%1 × %2"_s.arg(mode.width).arg(mode.height); !resolutions.contains(text))
                resolutions << text;
            if (mode.width == screen.mode.width && mode.height == screen.mode.height && !refreshes.contains(mode.refresh))
                refreshes << mode.refresh;
        }
        const auto choices = [](QStringList usual, const QString &now) {
            if (now.isEmpty())
                return QStringList();
            if (!usual.contains(now))
                usual << now;
            return usual;
        };
        const QSize size = screen.size();
        list << QVariantMap { { u"name"_s, screen.name }, { u"title"_s, screen.title }, { u"inches"_s, screen.inches }, { u"enabled"_s, screen.enabled },
            { u"x"_s, screen.position.x() }, { u"y"_s, screen.position.y() }, { u"width"_s, size.width() }, { u"height"_s, size.height() },
            { u"resolution"_s, u"%1 × %2"_s.arg(screen.mode.width).arg(screen.mode.height) }, { u"resolutions"_s, resolutions },
            { u"refresh"_s, screen.mode.refresh }, { u"refreshes"_s, refreshes }, { u"scale"_s, screen.scale },
            { u"transform"_s, screen.transform }, { u"transforms"_s, choices({ u"normal"_s, u"90"_s, u"180"_s, u"270"_s }, screen.transform) },
            { u"vrr"_s, screen.vrr }, { u"vrrs"_s, choices(niri() ? QStringList { u"off"_s, u"on"_s } : QStringList { u"disabled"_s, u"fullscreen"_s, u"always"_s }, screen.vrr) },
            { u"hdr"_s, screen.hdr }, { u"hdrs"_s, choices({ u"off"_s, u"auto"_s, u"on"_s }, screen.hdr) } };
    }
    return list;
}

bool Screens::dirty() const
{
    return !changes(m_real, m_draft).isEmpty();
}

void Screens::arrange(QList<Screen> *screens, const QString &moved)
{
    QList<Screen *> waiting;
    Screen *last = nullptr;
    for (Screen &screen : *screens)
        if (screen.enabled)
            screen.name == moved ? void(last = &screen) : waiting.append(&screen);
    std::stable_sort(waiting.begin(), waiting.end(), [](const Screen *one, const Screen *other) {
        return one->position.x() != other->position.x() ? one->position.x() < other->position.x() : one->position.y() < other->position.y();
    });

    QList<QRect> placed;
    const auto free = [&](const QRect &area) { return std::none_of(placed.begin(), placed.end(), [&](const QRect &one) { return one.intersects(area); }); };
    const auto held = [&](const QRect &area) { return placed.isEmpty() || std::any_of(placed.begin(), placed.end(), [&](const QRect &one) { return touch(one, area); }); };
    while (!waiting.isEmpty()) {
        // The ones that are already right stay where they are.
        auto next = std::find_if(waiting.begin(), waiting.end(), [&](const Screen *one) { return free(one->area()) && held(one->area()); });
        if (next == waiting.end()) {
            next = waiting.begin();
            (*next)->position = closest((*next)->position, (*next)->size(), placed);
        }
        placed << (*next)->area();
        waiting.erase(next);
    }
    if (last) {
        last->position = closest(last->position, last->size(), placed);
        placed << last->area();
    }

    // From the corner: old X11 applications do not like the other side of zero.
    QRect all;
    for (const QRect &area : std::as_const(placed))
        all |= area;
    for (Screen &screen : *screens)
        if (screen.enabled)
            screen.position -= all.topLeft();
}

void Screens::set(const QString &name, const QString &key, const QVariant &value)
{
    Screen *screen = find(m_draft, name);
    if (!screen || m_state != "idle"_L1)
        return;
    m_problem.clear();
    const QRect before = screen->area();
    const bool was = screen->enabled;
    if (key == "enabled"_L1) {
        const auto on = std::count_if(m_draft.cbegin(), m_draft.cend(), [](const Screen &one) { return one.enabled; });
        // The last one stays on.
        if (value.toBool() || on > 1)
            screen->enabled = value.toBool();
        if (screen->enabled && !was)
            for (const Screen &other : std::as_const(m_draft))
                if (other.enabled && other.name != name)
                    screen->position = { std::max(screen->position.x(), other.position.x() + other.size().width()), other.position.y() };
    } else if (key == "resolution"_L1 || key == "refresh"_L1) {
        // Another resolution keeps the speed when it can, or takes the fastest one.
        const Screen::Mode *best = nullptr;
        for (const Screen::Mode &mode : std::as_const(screen->modes)) {
            const bool fits = key == "refresh"_L1 ? mode.width == screen->mode.width && mode.height == screen->mode.height && mode.refresh == value.toInt()
                                                 : u"%1 × %2"_s.arg(mode.width).arg(mode.height) == value.toString();
            if (!fits)
                continue;
            const bool same = std::abs(mode.refresh - screen->mode.refresh) < 100;
            if (!best || same || (std::abs(best->refresh - screen->mode.refresh) >= 100 && mode.refresh > best->refresh))
                best = &mode;
        }
        if (best)
            screen->mode = *best;
    } else if (key == "scale"_L1)
        screen->scale = std::clamp(value.toDouble(), 0.5, 4.0);
    else if (key == "transform"_L1)
        screen->transform = value.toString();
    else if (key == "vrr"_L1)
        screen->vrr = value.toString();
    else if (key == "hdr"_L1)
        screen->hdr = value.toString();

    const QRect after = screen->area();
    if (after.size() != before.size() || was != screen->enabled) {
        // The ones on its right and under it follow its new sides.
        if (was && screen->enabled)
            for (Screen &other : m_draft) {
                if (other.name == name)
                    continue;
                if (other.position.x() >= before.x() + before.width())
                    other.position.rx() += after.width() - before.width();
                else if (other.position.y() >= before.y() + before.height())
                    other.position.ry() += after.height() - before.height();
            }
        arrange(&m_draft);
    }
    emit changed();
}

void Screens::move(const QString &name, int x, int y)
{
    Screen *screen = find(m_draft, name);
    if (!screen || m_state != "idle"_L1)
        return;
    m_problem.clear();
    screen->position = { x, y };
    arrange(&m_draft, name);
    emit changed();
}

void Screens::reset()
{
    if (m_state != "idle"_L1)
        return;
    m_draft = m_real;
    m_problem.clear();
    emit changed();
}

// ---- Try ---- //

static QVariantMap difference(const Screen &before, const Screen &after)
{
    QVariantMap values;
    if (before.enabled != after.enabled)
        values[u"enabled"_s] = after.enabled;
    if (!after.enabled)
        return values;
    // The settings of a screen that was off are not known: they are all given.
    const bool on = !before.enabled;
    if (on || before.mode != after.mode)
        values[u"mode"_s] = after.mode.text();
    if (on || std::abs(before.scale - after.scale) > 0.001)
        values[u"scale"_s] = after.scale;
    if (on || before.transform != after.transform)
        values[u"transform"_s] = after.transform;
    if (on || before.position != after.position)
        values[u"position"_s] = after.position;
    if (before.vrr != after.vrr)
        values[u"vrr"_s] = after.vrr;
    if (before.hdr != after.hdr)
        values[u"hdr"_s] = after.hdr;
    return values;
}

QList<QPair<Screen, QVariantMap>> Screens::changes(const QList<Screen> &before, const QList<Screen> &after)
{
    QList<QPair<Screen, QVariantMap>> list;
    for (qsizetype i = 0; i < after.size() && i < before.size(); ++i)
        list << qMakePair(after[i], difference(before[i], after[i]));
    // One place decided by hand: all of them are, or the compositor would move the others around it.
    if (std::any_of(list.cbegin(), list.cend(), [](const auto &change) { return change.second.contains(u"position"_s); }))
        for (auto &[screen, values] : list)
            if (screen.enabled)
                values[u"position"_s] = screen.position;
    list.removeIf([](const auto &change) { return change.second.isEmpty(); });
    return list;
}

QList<QByteArray> Screens::requests(const QList<Screen> &before, const QList<Screen> &after) const
{
    QList<QByteArray> list;
    QList<QByteArray> ends; // a screen goes off once the others are there
    for (const auto &[screen, values] : changes(before, after)) {
        if (!niri()) {
            const QMap<QString, QString> words = ScreenFile::umbrielWords(values);
            for (auto it = words.cbegin(); it != words.cend(); ++it)
                (it.key() == "enabled"_L1 && !screen.enabled ? ends : list) << command(u"config-set"_s, { key(m_sections.value(screen.name, screen.name), it.key()), it.value() });
            continue;
        }
        const auto send = [&](const QJsonValue &action) { list << line(QJsonObject { { u"Output"_s, QJsonObject { { u"output"_s, screen.name }, { u"action"_s, action } } } }); };
        const auto exactly = [](const QString &word, const QString &inside, const QJsonValue &value) {
            return QJsonObject { { word, QJsonObject { { inside, QJsonObject { { u"Specific"_s, value } } } } } };
        };
        if (values.contains(u"enabled"_s)) {
            send(screen.enabled ? u"On"_s : u"Off"_s);
            if (!screen.enabled)
                ends << list.takeLast();
        }
        if (values.contains(u"mode"_s))
            send(exactly(u"Mode"_s, u"mode"_s, QJsonObject { { u"width"_s, screen.mode.width }, { u"height"_s, screen.mode.height }, { u"refresh"_s, screen.mode.refresh / 1000.0 } }));
        if (values.contains(u"scale"_s))
            send(exactly(u"Scale"_s, u"scale"_s, screen.scale));
        if (values.contains(u"transform"_s)) {
            // "Normal", "90", "Flipped", "Flipped90"
            QString word = screen.transform;
            word.remove(u'-');
            word[0] = word[0].toUpper();
            send(QJsonObject { { u"Transform"_s, QJsonObject { { u"transform"_s, word } } } });
        }
        if (values.contains(u"vrr"_s))
            send(QJsonObject { { u"Vrr"_s, QJsonObject { { u"vrr"_s, QJsonObject { { u"vrr"_s, screen.vrr != "off"_L1 }, { u"on_demand"_s, screen.vrr == "demand"_L1 } } } } } });
        if (values.contains(u"position"_s))
            send(exactly(u"Position"_s, u"position"_s, QJsonObject { { u"x"_s, screen.position.x() }, { u"y"_s, screen.position.y() } }));
    }
    return list + ends;
}

// What takes the try away. Umbriel forgets it, but keeps a rotation that no file gives: the old values come first.
QList<QByteArray> Screens::release(bool back) const
{
    QList<QByteArray> list = back ? requests(m_draft, m_real) : QList<QByteArray>();
    if (niri())
        return list;
    for (const auto &[screen, values] : changes(m_real, m_draft))
        for (auto it = values.cbegin(); it != values.cend(); ++it)
            list << command(u"config-unset"_s, { key(m_sections.value(screen.name, screen.name), it.key()) });
    return list;
}

// The compositor takes another mode when the monitor refuses the one asked.
bool Screens::matches(const QList<Screen> &real) const
{
    for (const Screen &wanted : m_draft) {
        const auto it = std::find_if(real.begin(), real.end(), [&](const Screen &one) { return one.name == wanted.name; });
        if (it == real.end() || it->enabled != wanted.enabled)
            return false;
        if (wanted.enabled
            && (it->mode.width != wanted.mode.width || it->mode.height != wanted.mode.height || std::abs(it->mode.refresh - wanted.mode.refresh) > 100
                || std::abs(it->scale - wanted.scale) > 0.01 || it->transform != wanted.transform || it->position != wanted.position))
            return false;
    }
    return true;
}

void Screens::become(const QString &state)
{
    m_state = state;
    emit changed();
}

void Screens::finish(const QString &problem)
{
    m_timer.stop();
    m_problem = problem;
    m_old.clear();
    become(u"idle"_s);
    refresh();
}

QString Screens::root() const
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return folder + (niri() ? u"/niri/config.kdl"_s : u"/umbriel/config.toml"_s);
}

void Screens::apply()
{
    if (m_state != "idle"_L1 || !dirty())
        return;
    m_problem.clear();
    ++m_asked; // a reading on its way would describe the old screens
    m_reading = false;

    // Better to know now that the choice cannot be kept.
    m_sections.clear();
    for (const Screen &screen : std::as_const(m_draft)) {
        const ScreenFile::Place place = niri() ? ScreenFile::findNiri(root(), screen.names) : ScreenFile::findUmbriel(root(), screen.names);
        if (!place.section.isEmpty())
            m_sections[screen.name] = place.section;
        const QFileInfo file(place.file);
        const bool open = file.exists() ? file.isWritable() && QFileInfo(QFileInfo(file.canonicalFilePath()).path()).isWritable()
                                       : !QFileInfo::exists(file.path()) || QFileInfo(file.path()).isWritable();
        if (!open || (file.exists() && file.canonicalFilePath().startsWith("/nix/store/"_L1))) {
            finish(u"locked"_s);
            return;
        }
    }

    become(u"applying"_s);
    ask(requests(m_real, m_draft), [this](const Replies &replies) {
        if (std::any_of(replies.begin(), replies.end(), [](const QJsonValue &reply) { return reply.isUndefined(); })) {
            m_problem = u"refused"_s;
            restore();
            return;
        }
        m_seconds = trySeconds;
        m_timer.start();
        become(u"trying"_s);
        // The time for the monitor to change.
        QTimer::singleShot(1500, this, [this] {
            if (m_state != "trying"_L1)
                return;
            ask({ question() }, [this](const Replies &replies) {
                if (m_state != "trying"_L1 || matches(read(replies)))
                    return;
                m_problem = u"refused"_s;
                restore();
            });
        });
    });
}

void Screens::undo()
{
    if (m_state == "trying"_L1)
        restore();
}

void Screens::restore()
{
    m_timer.stop();
    const QList<QByteArray> back = release(true);
    become(u"applying"_s);
    ask(back, [this](const Replies &) {
        // Only a refusal keeps the choices on screen, to change one of them.
        if (m_problem.isEmpty())
            m_draft = m_real;
        finish(m_problem);
    });
}

void Screens::cancel()
{
    if (m_state == "idle"_L1)
        return;
    ++m_asked;
    m_timer.stop();
    // Once written, the choice stays.
    talk(m_socket, release(m_old.isEmpty()));
    m_state = u"idle"_s;
    m_draft = m_real;
}

// ---- Keep ---- //

void Screens::check(const std::function<void(bool)> &answer)
{
    auto *watcher = new QFutureWatcher<bool>(this);
    const int number = ++m_asked;
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, number, answer] {
        watcher->deleteLater();
        if (number == m_asked)
            answer(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([root = root(), niri = niri()] {
        if (!QFileInfo::exists(root))
            return false;
        QProcess process;
        process.start(niri ? u"niri"_s : u"umbriel"_s,
            niri ? QStringList { u"validate"_s, u"-c"_s, root } : QStringList { u"config"_s, u"validate"_s, u"--json"_s, u"-c"_s, root });
        // Without an answer, the compositor itself keeps its old settings when it finds an error.
        if (!process.waitForFinished(5000) || process.exitStatus() != QProcess::NormalExit)
            return false;
        if (niri)
            return process.exitCode() != 0;
        // Umbriel is not happy with a simple warning either: only the errors count.
        const QJsonArray notes = QJsonDocument::fromJson(process.readAllStandardOutput()).object()["diagnostics"_L1].toArray();
        return std::any_of(notes.begin(), notes.end(), [](const QJsonValue &note) { return note["severity"_L1].toString() == "error"_L1; });
    }));
}

void Screens::keep()
{
    if (m_state != "trying"_L1)
        return;
    m_timer.stop();
    become(u"saving"_s);
    // An error that was already there would hide the change: the compositor reads nothing until it is gone.
    check([this](bool wrong) { wrong ? putBack(u"broken"_s) : write(); });
}

void Screens::write()
{
    m_old.clear();
    QMap<QString, QString> texts;
    for (const auto &[screen, values] : changes(m_real, m_draft)) {
        const ScreenFile::Place place = niri() ? ScreenFile::findNiri(root(), screen.names) : ScreenFile::findUmbriel(root(), screen.names);
        if (!texts.contains(place.file)) {
            const bool exists = QFileInfo::exists(place.file);
            QString text = readText(place.file);
            m_old[place.file] = exists ? (text.isNull() ? u""_s : text) : QString();
            if (!exists) {
                // The session uses the settings of the system: the new file starts from them.
                const QString name = niri() ? u"/etc/niri/config.kdl"_s : QStandardPaths::locate(QStandardPaths::GenericConfigLocation, u"umbriel/config.toml"_s);
                const QString shared = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"umbriel/config.toml"_s);
                const QString source = QFileInfo::exists(name) ? name : niri() ? QString() : shared;
                if (source.isEmpty()) {
                    m_old.clear();
                    putBack(u"locked"_s);
                    return;
                }
                text = niri() ? u"include \"%1\"\n"_s.arg(source) : u"[include]\nfiles = [\"%1\"]\n"_s.arg(source);
            }
            texts[place.file] = text;
        }
        const QString text = texts[place.file];
        texts[place.file] = niri() ? ScreenFile::editNiri(text, place.section, screen.name, values) : ScreenFile::editUmbriel(text, place.section, screen.name, values);
        if (texts[place.file].isEmpty()) {
            m_old.clear();
            putBack(u"broken"_s);
            return;
        }
    }
    for (auto it = texts.cbegin(); it != texts.cend(); ++it)
        if (!QDir().mkpath(QFileInfo(it.key()).path()) || !writeText(it.key(), it.value())) {
            putBack(u"locked"_s);
            return;
        }

    check([this](bool wrong) {
        if (wrong)
            putBack(u"broken"_s);
        else if (niri()) {
            m_real = m_draft;
            finish({});
        } else
            settle(15);
    });
}

// Umbriel reads its files by itself. The try goes away once the files say the same, so the screens do not change twice.
void Screens::settle(int tries)
{
    ask({ command(u"config-dump"_s) }, [this, tries](const Replies &replies) {
        const QJsonObject rules = replies.value(0)["base"_L1]["output"_L1].toObject();
        bool read = true;
        for (const auto &[screen, values] : changes(m_real, m_draft)) {
            const QJsonObject rule = rules[m_sections.value(screen.name, screen.name)].toObject();
            for (auto it = values.cbegin(); it != values.cend(); ++it) {
                const QJsonValue now = rule[it.key()];
                if (it.key() == "position"_L1)
                    read &= now[0].toInt(-1) == screen.position.x() && now[1].toInt(-1) == screen.position.y();
                else if (it.key() == "scale"_L1)
                    read &= std::abs(now.toDouble() - screen.scale) < 0.001;
                else if (it.key() == "enabled"_L1)
                    read &= now.toBool() == screen.enabled;
                else if (it.key() == "mode"_L1)
                    read &= now.toString().startsWith(it->toString().section(u'@', 0, 0));
                else
                    read &= now.toString() == it->toString();
            }
        }
        if (!read && tries > 0) {
            QTimer::singleShot(200, this, [this, tries] {
                if (m_state == "saving"_L1)
                    settle(tries - 1);
            });
            return;
        }
        if (!read) {
            putBack(u"other"_s);
            return;
        }
        ask(release(false), [this](const Replies &) {
            QTimer::singleShot(700, this, [this] {
                if (m_state != "saving"_L1)
                    return;
                ask({ question() }, [this](const Replies &replies) {
                    if (!matches(this->read(replies))) {
                        putBack(u"other"_s);
                        return;
                    }
                    m_real = m_draft;
                    finish({});
                });
            });
        });
    });
}

// The files as they were, then the screens.
void Screens::putBack(const QString &problem)
{
    for (auto it = m_old.cbegin(); it != m_old.cend(); ++it)
        it->isNull() ? void(QFile::remove(it.key())) : void(writeText(it.key(), *it));
    m_problem = problem;
    restore();
}
