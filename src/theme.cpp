#include "theme.h"

#include "ansitext.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

const QVariantMap darkColors {
    { u"window"_s, u"#0e1226"_s }, { u"sidebar"_s, u"#090c1a"_s }, { u"surface"_s, u"#151a34"_s },
    { u"surfaceHover"_s, u"#1b2142"_s }, { u"surfaceAlt"_s, u"#252d57"_s }, { u"border"_s, u"#2d365c"_s },
    { u"text"_s, u"#eef0ff"_s }, { u"textMuted"_s, u"#a8b2de"_s }, { u"accent"_s, u"#ff4769"_s },
    { u"accentHover"_s, u"#ff6b87"_s }, { u"accentSoft"_s, u"#26ff4769"_s }, { u"onAccent"_s, u"#16050b"_s },
    { u"second"_s, u"#a49eff"_s }, { u"secondSoft"_s, u"#268f88ff"_s }, { u"danger"_s, u"#ff8f6b"_s },
    { u"dangerSoft"_s, u"#26ff6e40"_s }, { u"warning"_s, u"#f2c97d"_s }, { u"warningSoft"_s, u"#22f2c97d"_s },
    { u"scrim"_s, u"#99000000"_s },
};

const QVariantMap lightColors {
    { u"window"_s, u"#f0ebfc"_s }, { u"sidebar"_s, u"#e6defa"_s }, { u"surface"_s, u"#faf8ff"_s },
    { u"surfaceHover"_s, u"#ffffff"_s }, { u"surfaceAlt"_s, u"#d9cef6"_s }, { u"border"_s, u"#cbbcf2"_s },
    { u"text"_s, u"#191033"_s }, { u"textMuted"_s, u"#4d3d7a"_s }, { u"accent"_s, u"#9e103f"_s },
    { u"accentHover"_s, u"#7f0a31"_s }, { u"accentSoft"_s, u"#1f9e103f"_s }, { u"onAccent"_s, u"#fff2f6"_s },
    { u"second"_s, u"#4324bf"_s }, { u"secondSoft"_s, u"#1f4324bf"_s }, { u"danger"_s, u"#962408"_s },
    { u"dangerSoft"_s, u"#1f962408"_s }, { u"warning"_s, u"#704206"_s }, { u"warningSoft"_s, u"#1f804c08"_s },
    { u"scrim"_s, u"#66000000"_s },
};

} // namespace

Theme::Theme(QObject *parent)
    : QObject(parent)
    , m_folder(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/nihility-center"_s)
{
    readSettings();

    QDir().mkpath(m_folder);
    m_watcher.addPath(m_folder);
    m_settle.setSingleShot(true);
    m_settle.setInterval(150);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_settle, qOverload<>(&QTimer::start));
    connect(&m_settle, &QTimer::timeout, this, [this] {
        readSettings();
        load();
    });
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &Theme::load);
    load();
}

// Again when the file changes: another application of the family can write it.
void Theme::readSettings()
{
    const QSettings settings(m_folder + u"/settings.ini"_s, QSettings::IniFormat);
    m_choice = settings.value("theme").toString();
    if (const QStringList folded = settings.value("folded").toStringList(); folded != m_folded) {
        m_folded = folded;
        emit foldedChanged();
    }
    if (const bool announce = settings.value("announce", true).toBool(); announce != m_announce) {
        m_announce = announce;
        emit announceChanged();
    }
    if (const bool announce = settings.value("announceFlakes", true).toBool(); announce != m_announceFlakes) {
        m_announceFlakes = announce;
        emit announceFlakesChanged();
    }
    if (const bool folded = settings.value("menuFolded", false).toBool(); folded != m_menuFolded) {
        m_menuFolded = folded;
        emit menuFoldedChanged();
    }
    if (const bool offer = settings.value("offerSave", true).toBool(); offer != m_offerSave) {
        m_offerSave = offer;
        emit offerSaveChanged();
    }
    if (const QStringList hidden = settings.value("hidden").toStringList(); hidden != m_hidden) {
        m_hidden = hidden;
        emit hiddenChanged();
    }
    if (const double transparency = std::clamp(settings.value("transparency").toDouble(), 0.0, maxTransparency()); transparency != m_transparency) {
        m_transparency = transparency;
        emit transparencyChanged();
        emit quietChanged();
    }
    QString language = settings.value("language").toString();
    if (language != "fr"_L1 && language != "en"_L1)
        language.clear();
    if (language != m_language) {
        m_language = language;
        useLanguage();
        emit languageChanged();
    }
}

// Without a choice, matugen is used as soon as it writes its file.
QString Theme::choice() const
{
    if (m_choice == "light"_L1 || m_choice == "dark"_L1)
        return m_choice;
    return m_matugen.isEmpty() ? u"dark"_s : u"matugen"_s;
}

void Theme::setChoice(const QString &choice)
{
    m_choice = choice;
    QSettings(m_folder + u"/settings.ini"_s, QSettings::IniFormat).setValue("theme", choice);
    load();
}

void Theme::setTransparency(double value)
{
    m_transparency = std::clamp(std::round(value * 100) / 100, 0.0, maxTransparency());
    emit transparencyChanged();
    emit quietChanged();
}

QColor Theme::quiet() const
{
    const QColor muted(m_colors[u"textMuted"_s].toString());
    const QColor strong(m_colors[u"text"_s].toString());
    const double part = std::min(1.0, m_transparency * 2);
    const auto mix = [part](int from, int to) { return int(std::lround(from + (to - from) * part)); };
    return QColor(mix(muted.red(), strong.red()), mix(muted.green(), strong.green()), mix(muted.blue(), strong.blue()));
}

// Opaque without transparency, then quickly see-through.
QColor Theme::seeThrough(const QString &color, double part) const
{
    QColor result(m_colors[color].toString());
    result.setAlphaF(float(1 - std::min({ part, m_transparency * 2, shownAtMost() })));
    return result;
}

// Called when the slider is released, not at each step.
void Theme::save() const
{
    QSettings(m_folder + u"/settings.ini"_s, QSettings::IniFormat).setValue("transparency", m_transparency);
}

void Theme::setLanguage(const QString &language)
{
    if (language == m_language)
        return;
    m_language = language;
    QSettings(m_folder + u"/settings.ini"_s, QSettings::IniFormat).setValue("language", language);
    useLanguage();
    emit languageChanged();
}

void Theme::setAnnounce(bool on)
{
    if (on == m_announce)
        return;
    m_announce = on;
    QSettings(m_folder + u"/settings.ini"_s, QSettings::IniFormat).setValue("announce", on);
    emit announceChanged();
}

void Theme::setAnnounceFlakes(bool on)
{
    if (on == m_announceFlakes)
        return;
    m_announceFlakes = on;
    QSettings(m_folder + u"/settings.ini"_s, QSettings::IniFormat).setValue("announceFlakes", on);
    emit announceFlakesChanged();
}

void Theme::setMenuFolded(bool on)
{
    if (on == m_menuFolded)
        return;
    m_menuFolded = on;
    QSettings(m_folder + u"/settings.ini"_s, QSettings::IniFormat).setValue("menuFolded", on);
    emit menuFoldedChanged();
}

void Theme::setOfferSave(bool on)
{
    if (on == m_offerSave)
        return;
    m_offerSave = on;
    QSettings(m_folder + u"/settings.ini"_s, QSettings::IniFormat).setValue("offerSave", on);
    emit offerSaveChanged();
}

// Closes an open category, or opens a closed one.
void Theme::fold(const QString &category)
{
    if (!m_folded.removeOne(category))
        m_folded.append(category);
    QSettings(m_folder + u"/settings.ini"_s, QSettings::IniFormat).setValue("folded", m_folded);
    emit foldedChanged();
}

void Theme::hide(const QString &advice)
{
    if (m_hidden.contains(advice))
        return;
    m_hidden.append(advice);
    QSettings(m_folder + u"/settings.ini"_s, QSettings::IniFormat).setValue("hidden", m_hidden);
    emit hiddenChanged();
}

bool Theme::french() const
{
    return QLocale().language() == QLocale::French;
}

// The whole program reads its language from the default locale.
void Theme::useLanguage() const
{
    const QLocale system = QLocale::system();
    const QLocale::Language wanted = m_language == "fr"_L1 ? QLocale::French
        : m_language == "en"_L1                           ? QLocale::English
                                                           : system.language();
    QLocale::setDefault(wanted == system.language() ? system : QLocale(wanted));
}

// Three colors of each theme, for the menu.
QVariantList Theme::choices() const
{
    const auto entry = [](const QString &id, const QVariantMap &colors) {
        return QVariantMap { { u"id"_s, id }, { u"available"_s, !colors.isEmpty() },
            { u"colors"_s, QVariantList { colors[u"window"_s], colors[u"accent"_s], colors[u"second"_s] } } };
    };
    return { entry(u"dark"_s, darkColors), entry(u"light"_s, lightColors), entry(u"matugen"_s, m_matugen) };
}

QString Theme::paint(const QString &output) const
{
    return AnsiText::html(output, m_terminal);
}

// The ones of the wallpaper are in the files of the terminals: matugen writes them with DankMaterialShell and with Noctalia.
QVariantMap Theme::terminalColors(bool own)
{
    const QDir config = QFileInfo(m_folder).dir();
    for (const QString &name : { u"underterm/colors"_s, u"ghostty/themes/dankcolors"_s }) {
        QFile file(config.filePath(name));
        if (!own || !file.open(QIODevice::ReadOnly))
            continue;
        m_watcher.addPaths({ file.fileName(), QFileInfo(file).path() });
        if (const QVariantMap found = AnsiText::palette(QString::fromUtf8(file.readAll())); !found.isEmpty())
            return found;
    }
    // Without them, the closest colors of the interface.
    const bool dark = QColor(m_colors[u"window"_s].toString()).lightnessF() < 0.5;
    const QString green = dark ? u"#8fd6a0"_s : u"#1f6b36"_s;
    const QString cyan = dark ? u"#7fd3dc"_s : u"#0b6470"_s;
    const auto color = [this](const QString &name) { return m_colors[name].toString(); };
    QStringList palette { color(u"border"_s), color(u"danger"_s), green, color(u"warning"_s), color(u"accent"_s), color(u"second"_s), cyan, color(u"textMuted"_s) };
    palette += palette;
    palette[8] = color(u"textMuted"_s);
    palette[15] = color(u"text"_s);
    return { { u"background"_s, color(u"sidebar"_s) }, { u"foreground"_s, color(u"textMuted"_s) }, { u"palette"_s, palette } };
}

// A missing or wrong color keeps the built-in one.
void Theme::load()
{
    const QString path = m_folder + u"/theme.json"_s;
    m_watcher.addPath(path);
    QFile file(path);
    QJsonObject data;
    if (file.open(QIODevice::ReadOnly))
        data = QJsonDocument::fromJson(file.readAll()).object();

    // Some desktops say "no preference" when they are light, so the mode written by matugen comes first.
    const QString mode = data["mode"_L1].toString();
    const bool dark = mode == "dark"_L1
        || (mode != "light"_L1 && QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light);
    const QJsonObject own = data[dark ? "dark"_L1 : "light"_L1].toObject();
    m_matugen = own.isEmpty() ? QVariantMap() : dark ? darkColors : lightColors;
    for (auto it = own.begin(); it != own.end(); ++it)
        if (m_matugen.contains(it.key()) && QColor::isValidColorName(it->toString()))
            m_matugen[it.key()] = it->toString();
    // Under the pointer: the accent, a little closer to the text. The one of matugen can hide the words of a button.
    if (!own.isEmpty()) {
        const QColor accent(m_matugen[u"accent"_s].toString());
        const QColor text(m_matugen[u"text"_s].toString());
        const auto closer = [](float from, float to) { return from + (to - from) * 0.15F; };
        m_matugen[u"accentHover"_s] = QColor::fromRgbF(closer(accent.redF(), text.redF()), closer(accent.greenF(), text.greenF()), closer(accent.blueF(), text.blueF())).name();
    }

    m_hero = { u"#160a2b"_s, u"#4a1a80"_s, u"#b3173f"_s };
    if (choice() == "matugen"_L1) {
        m_colors = m_matugen;
        const QJsonArray stops = data["hero"_L1]["stops"_L1].toArray();
        for (int i = 0; i < std::min<int>(3, stops.size()); ++i)
            if (QColor::isValidColorName(stops[i].toString()))
                m_hero[i] = stops[i].toString();
    } else {
        m_colors = choice() == "light"_L1 ? lightColors : darkColors;
    }
    m_terminal = terminalColors(choice() == "matugen"_L1);
    emit changed();
    emit quietChanged();
}
