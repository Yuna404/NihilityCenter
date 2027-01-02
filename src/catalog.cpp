#include "catalog.h"
#include "channels.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <QtConcurrent>

#include <algorithm>
#include <numeric>
#include <tuple>
#include <utility>
#include <malloc.h>
#include <zlib.h>

using namespace Qt::StringLiterals;

namespace {

// Without capitals nor accents: "Éditeur" is found with "editeur".
QString simple(const QString &text)
{
    const QString lower = text.toLower();
    if (std::all_of(lower.begin(), lower.end(), [](QChar c) { return c.unicode() < 128; }))
        return lower;
    QString plain = lower.normalized(QString::NormalizationForm_D);
    plain.removeIf([](QChar c) { return c.category() == QChar::Mark_NonSpacing; });
    return plain;
}

// "VS Code", "vs-code" and "vscode" are the same name.
QString tight(const QString &name)
{
    QString word = name.toLower();
    word.removeIf([](QChar c) { return c == u' ' || c == u'-' || c == u'_'; });
    return word;
}

const QString flathubUrl = u"https://dl.flathub.org/repo/appstream/x86_64/"_s;

QJsonObject readObject(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

QByteArray gunzip(const QByteArray &data)
{
    z_stream stream {};
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK)
        return {};
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.data()));
    stream.avail_in = data.size();

    QByteArray result;
    QByteArray chunk(1 << 20, Qt::Uninitialized);
    int status = Z_OK;
    while (status == Z_OK) {
        stream.next_out = reinterpret_cast<Bytef *>(chunk.data());
        stream.avail_out = chunk.size();
        status = inflate(&stream, Z_NO_FLUSH);
        result.append(chunk.constData(), chunk.size() - stream.avail_out);
    }
    inflateEnd(&stream);
    return status == Z_STREAM_END ? result : QByteArray();
}

// ---- nixpkgs ---- //

// The libraries of a language are left out, nobody installs them as an application.
QList<App> parseNixpkgs(const QByteArray &json)
{
    QList<App> apps;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    apps.reserve(30000);
    for (auto it = root.begin(); it != root.end(); ++it) {
        const QString path = it.key().section(u'.', 2);
        const bool nested = path.contains(u'.');
        if (path.isEmpty() || (nested && !path.startsWith("kdePackages."_L1)))
            continue;
        const QJsonObject value = it->toObject();
        App app;
        app.attribute = path;
        app.key = u"nix:"_s + path;
        app.packageName = value["pname"_L1].toString();
        app.name = nested ? path.section(u'.', 1) : path;
        app.summary = value["description"_L1].toString();
        app.nixVersion = value["version"_L1].toString();
        apps.append(app);
    }
    return apps;
}

// ---- Flathub ---- //

// Keeps the text in the language of the interface, or in English.
thread_local QString wantedLanguage;

struct Localized {
    QString text;
    QString english;
    int rank = -1;

    void offer(const QString &language, const QString &value)
    {
        const QString &name = wantedLanguage;
        const int score = language.isEmpty() ? 0
            : language == name                ? 2
            : language == name.section(u'_', 0, 0) ? 1
                                                   : -1;
        if (score == 0)
            english = value;
        if (score > rank) {
            rank = score;
            text = value;
        }
    }
};

QString readDescription(QXmlStreamReader &xml)
{
    QStringList blocks;
    while (xml.readNextStartElement()) {
        if (xml.name() == "p"_L1) {
            blocks << xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
        } else if (xml.name() == "ul"_L1 || xml.name() == "ol"_L1) {
            QStringList items;
            while (xml.readNextStartElement())
                items << u"•  "_s + xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
            blocks << items.join(u'\n');
        } else {
            xml.skipCurrentElement();
        }
    }
    return blocks.join(u"\n\n"_s);
}

QString readScreenshot(QXmlStreamReader &xml)
{
    QString best;
    int bestWidth = 0;
    while (xml.readNextStartElement()) {
        if (xml.name() != "image"_L1) {
            xml.skipCurrentElement();
            continue;
        }
        const auto attributes = xml.attributes();
        const bool translated = !attributes.value("xml:lang"_L1).isEmpty();
        const int width = attributes.value("width"_L1).toInt();
        const bool thumbnail = attributes.value("type"_L1) == "thumbnail"_L1;
        const QString url = xml.readElementText().trimmed();
        if (!translated && thumbnail && width <= 1300 && width > bestWidth && url.startsWith("https://"_L1)) {
            best = url;
            bestWidth = width;
        }
    }
    return best;
}

App readComponent(QXmlStreamReader &xml)
{
    App app;
    Localized name, summary, description, developer;
    const auto language = [&xml] { return xml.attributes().value("xml:lang"_L1).toString(); };

    while (xml.readNextStartElement()) {
        const auto tag = xml.name();
        if (tag == "name"_L1) {
            const QString lang = language();
            name.offer(lang, xml.readElementText().simplified());
        } else if (tag == "summary"_L1) {
            const QString lang = language();
            summary.offer(lang, xml.readElementText().simplified());
        } else if (tag == "description"_L1) {
            const QString lang = language();
            description.offer(lang, readDescription(xml));
        } else if (tag == "developer"_L1) {
            while (xml.readNextStartElement()) {
                const QString lang = language();
                if (xml.name() == "name"_L1)
                    developer.offer(lang, xml.readElementText().simplified());
                else
                    xml.skipCurrentElement();
            }
        } else if (tag == "bundle"_L1) {
            // app/<id>/<architecture>/<branch>
            const QString bundle = xml.readElementText();
            if (bundle.startsWith("app/"_L1))
                app.flatpak = bundle.section(u'/', 1, 1);
        } else if (tag == "url"_L1 && xml.attributes().value("type"_L1) == "homepage"_L1) {
            app.homepage = xml.readElementText().trimmed();
        } else if (tag == "categories"_L1) {
            while (xml.readNextStartElement())
                app.categories << xml.readElementText().trimmed();
        } else if (tag == "screenshots"_L1) {
            while (xml.readNextStartElement()) {
                const QString url = readScreenshot(xml);
                if (!url.isEmpty() && app.screenshots.size() < 5)
                    app.screenshots << url;
            }
        } else if (tag == "releases"_L1) {
            while (xml.readNextStartElement()) {
                if (app.flatpakVersion.isEmpty())
                    app.flatpakVersion = xml.attributes().value("version"_L1).toString();
                xml.skipCurrentElement();
            }
        } else if (tag == "custom"_L1 || tag == "metadata"_L1) {
            while (xml.readNextStartElement()) {
                const bool key = xml.attributes().value("key"_L1) == "flathub::verification::verified"_L1;
                const QString value = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                app.verified = app.verified || (key && value.trimmed() == "true"_L1);
            }
        } else {
            xml.skipCurrentElement();
        }
    }

    app.key = u"flathub:"_s + app.flatpak;
    app.name = name.text;
    app.summary = summary.text;
    app.description = description.text;
    app.developer = developer.text;
    app.englishSummary = summary.english;
    app.englishDescription = description.english;
    app.icon = flathubUrl + u"icons/128x128/"_s + app.flatpak + u".png"_s;
    return app;
}

QList<App> parseFlathub(const QByteArray &xmlData, const QString &language)
{
    wantedLanguage = language;
    QList<App> apps;
    QSet<QString> known;
    QXmlStreamReader xml(xmlData);
    if (!xml.readNextStartElement())
        return apps;
    while (xml.readNextStartElement()) {
        const auto type = xml.attributes().value("type"_L1);
        if (xml.name() != "component"_L1 || (type != "desktop-application"_L1 && type != "desktop"_L1)) {
            xml.skipCurrentElement();
            continue;
        }
        const App app = readComponent(xml);
        if (app.flatpak.isEmpty() || app.name.isEmpty() || known.contains(app.flatpak))
            continue;
        known.insert(app.flatpak);
        apps.append(app);
    }
    return xml.hasError() ? QList<App>() : apps;
}

// ---- Icons ---- //

// The generic icon of an application: its categories first, then the words of its description.
QString kindOf(const App &app)
{
    static const QList<std::pair<QString, QString>> categories {
        { u"WebBrowser"_s, u"browser"_s }, { u"Game"_s, u"game"_s }, { u"InstantMessaging"_s, u"chat"_s },
        { u"Chat"_s, u"chat"_s }, { u"VideoConference"_s, u"chat"_s }, { u"Email"_s, u"mail"_s },
        { u"TerminalEmulator"_s, u"terminal"_s }, { u"Audio"_s, u"music"_s }, { u"Music"_s, u"music"_s },
        { u"Video"_s, u"video"_s }, { u"AudioVideo"_s, u"video"_s }, { u"Graphics"_s, u"image"_s },
        { u"Development"_s, u"code"_s }, { u"Office"_s, u"document"_s }, { u"Education"_s, u"book"_s },
        { u"Science"_s, u"book"_s }, { u"System"_s, u"settings"_s }, { u"Settings"_s, u"settings"_s },
        { u"Network"_s, u"browser"_s },
    };
    for (const auto &[category, kind] : categories)
        if (app.categories.contains(category))
            return kind;

    static const QList<std::pair<QRegularExpression, QString>> hints = [] {
        const QList<std::pair<QString, QString>> source {
            { u"web browser|internet browser"_s, u"browser"_s },
            { u"games?|gaming|emulators? for|game launcher|steam|proton(?![ -]?(pass|mail|vpn|drive|calendar|authenticator))|minecraft|roguelike|shooter|chess"_s, u"game"_s },
            { u"terminal emulator|shell prompt|command[- ]line shell"_s, u"terminal"_s },
            { u"e-?mail|mail client"_s, u"mail"_s },
            { u"chat|messaging|messenger|matrix client|irc|voip"_s, u"chat"_s },
            { u"music|audio|sound|midi|synthesizer|podcasts?|equalizer"_s, u"music"_s },
            { u"video|movies?|media player|streaming|subtitles?"_s, u"video"_s },
            { u"images?|photos?|drawing|painting|graphics editor|wallpapers?|screenshots?"_s, u"image"_s },
            { u"fonts?|typeface"_s, u"font"_s },
            { u"compiler|debugger|ide|code editor|text editor|programming|linter|language server|git|sdk"_s, u"code"_s },
            { u"pdf|documents?|office|spreadsheets?|markdown|notes?"_s, u"document"_s },
            { u"dictionary|learning|math|e-?books?"_s, u"book"_s },
            { u"system monitor|disk|partition|backup|bluetooth|kernel|driver|drivers"_s, u"settings"_s },
            { u"command[- ]line|cli|tui"_s, u"terminal"_s },
        };
        QList<std::pair<QRegularExpression, QString>> list;
        for (const auto &[words, kind] : source)
            list.append({ QRegularExpression(u"\\b("_s + words + u")\\b"_s, QRegularExpression::CaseInsensitiveOption), kind });
        return list;
    }();
    for (const auto &[words, kind] : hints)
        if (words.match(app.englishSummary.isEmpty() ? app.summary : app.englishSummary).hasMatch())
            return kind;
    return u"package"_s;
}

// ---- Merge ---- //

QString normalized(const QString &text)
{
    QString result;
    for (const QChar c : text.toLower())
        if (c.isLetterOrNumber())
            result.append(c);
    return result;
}

QSet<QString> words(const QString &text)
{
    static const QRegularExpression separator(u"[^\\p{L}\\p{N}]+"_s);
    static const QSet<QString> common {
        u"with"_s, u"your"_s, u"from"_s, u"that"_s, u"this"_s, u"application"_s, u"program"_s,
        u"simple"_s, u"tool"_s, u"linux"_s, u"free"_s, u"open"_s, u"source"_s, u"desktop"_s, u"based"_s,
        u"gnome"_s, u"using"_s, u"written"_s, u"modern"_s, u"easy"_s, u"fast"_s, u"software"_s };
    QSet<QString> result;
    for (QString word : text.toLower().split(separator, Qt::SkipEmptyParts)) {
        if (word.size() < 4 || common.contains(word))
            continue;
        if (word.endsWith(u's'))
            word.chop(1);
        result.insert(word);
    }
    return result;
}

// Finds the nixpkgs attribute of a Flathub application, or nothing when it is not certain:
// a wrong answer would install another program.
QString matchAttribute(const App &app, const QHash<QString, QStringList> &names,
    const QHash<QString, const App *> &nix, const QJsonObject &known)
{
    if (known.contains(app.flatpak)) {
        const QString attribute = known[app.flatpak].toString();
        return nix.contains(attribute) ? attribute : QString();
    }

    const QString last = app.flatpak.section(u'.', -1);
    const QString name = normalized(app.name);
    const bool gnome = app.flatpak.startsWith("org.gnome."_L1);
    const bool kde = app.flatpak.startsWith("org.kde."_L1);
    if (gnome) {
        const QString attribute = u"gnome-"_s + last.toLower();
        if (nix.contains(attribute))
            return attribute;
    }
    if (kde)
        return nix.contains(u"kdePackages."_s + last) ? u"kdePackages."_s + last : QString();

    // The two descriptions must have something in common, the same name is not enough.
    static const QRegularExpression console(u"\\b(cli|command[- ]line)\\b"_s, QRegularExpression::CaseInsensitiveOption);
    const QSet<QString> summary = words(app.englishSummary);
    const bool sameId = normalized(last) == name && name.size() >= 5;
    for (const QString &attribute : names.value(name)) {
        const QString text = nix.value(attribute)->summary;
        if (console.match(text).hasMatch() && !console.match(app.englishSummary).hasMatch())
            continue;
        const QSet<QString> other = words(text);
        if (summary.intersects(other) || (sameId && words(app.englishDescription).intersects(other)))
            return attribute;
    }
    return {};
}

// ---- Editions ---- //

// The same application under several names: firefox-esr, firefox-beta-bin... Gives the usual one and what is special,
// or nothing when it is not certain: another program would be hidden from the search.
std::pair<QString, QString> editionOf(const App &app, const QHash<QString, const App *> &nix)
{
    static const QRegularExpression ending(
        u"[-_](?:(?<parts>unwrapped|wrapped)|(?<ready>bin-universal|bin)|(?<test>beta|canary|ptb|development|devedition|nightly|git|unstable)"
        "|(?<calm>esr|esr-\\d+|still|stable|lts)|(?<fresh>fresh|latest)|(?<look>qt[56]?|gtk[234]?)|(?<more>with-plugins|with-extensions|full)"
        "|(?<less>minimal)|(?<card>cuda|rocm|hip|vulkan)|(?<phone>mobile))$"_s);
    static const QStringList kinds { u"parts"_s, u"ready"_s, u"test"_s, u"calm"_s, u"fresh"_s, u"look"_s, u"more"_s, u"less"_s, u"card"_s, u"phone"_s };
    if (app.attribute.contains(u'.') || app.summary.isEmpty())
        return {};
    const auto same = [&app](const App *other) {
        if (!other || other->summary.isEmpty())
            return false;
        const QSet<QString> mine = words(app.summary);
        const QSet<QString> theirs = words(other->summary);
        return app.summary == other->summary || QSet<QString>(mine).intersect(theirs).size() * 2 >= std::max<int>(2, std::min(mine.size(), theirs.size()));
    };

    std::pair<QString, QString> result;
    QString first;
    QString name = app.attribute;
    for (QRegularExpressionMatch match = ending.match(name); match.hasMatch(); match = ending.match(name)) {
        // firefox-beta-bin: that it is a beta matters more.
        if (first.isEmpty() || first == "ready"_L1)
            first = *std::find_if(kinds.begin(), kinds.end(), [&match](const QString &kind) { return match.hasCaptured(kind); });
        name.truncate(match.capturedStart());
        if (same(nix.value(name)))
            result = { name, first };
    }
    // Another name of the same package: gimp3 and gimp.
    const App *usual = nix.value(app.packageName);
    if (result.first.isEmpty() && usual && usual->attribute != app.attribute && usual->packageName == app.packageName
        && usual->nixVersion == app.nixVersion && usual->summary == app.summary)
        result = { usual->attribute, u"same"_s };
    return result;
}

Index buildIndex(QList<App> nix, const QList<App> &flathub)
{
    Index index;
    nix.detach(); // the pointers below stay right
    const QJsonObject known = readObject(u":/qt/qml/NihilityCenter/data/matches.json"_s);
    const QJsonObject featured = readObject(u":/qt/qml/NihilityCenter/data/featured.json"_s);

    QHash<QString, const App *> attributes;
    QHash<QString, QStringList> names;
    for (const App &app : std::as_const(nix)) {
        attributes.insert(app.attribute, &app);
        if (!app.attribute.contains(u'.'))
            names[normalized(app.attribute)].append(app.attribute);
    }

    // Before the merge: the descriptions of nixpkgs are compared together.
    for (App &app : nix)
        std::tie(app.parent, app.edition) = editionOf(app, attributes);
    for (App &app : nix) {
        // backintime and backintime-qt point to each other: the shorter name is the usual one.
        if (const App *above = attributes.value(app.parent); above && above->parent == app.attribute
            && std::pair(app.attribute.size(), app.attribute) < std::pair(above->attribute.size(), above->attribute)) {
            app.parent.clear();
            app.edition.clear();
        }
    }
    for (App &app : nix) {
        // gimp3-with-plugins is the same as gimp-with-plugins, which is an edition of gimp.
        // A few steps only: a circle would never end.
        for (int i = 0; i < 5; ++i)
            if (const App *above = attributes.value(app.parent); above && !above->parent.isEmpty() && above->parent != app.attribute)
                app.parent = above->parent;
    }

    // https://usebottles.com/blog/an-open-letter
    static const QSet<QString> flathubFirst { u"com.usebottles.bottles"_s };
    QSet<QString> used;
    for (App app : flathub) {
        app.flathubFirst = flathubFirst.contains(app.flatpak);
        const QString attribute = matchAttribute(app, names, attributes, known);
        if (!attribute.isEmpty() && !used.contains(attribute)) {
            const App *source = attributes.value(attribute);
            used.insert(attribute);
            app.attribute = attribute;
            app.packageName = source->packageName;
            app.nixVersion = source->nixVersion;
        }
        index.apps.append(app);
    }
    for (const App &app : std::as_const(nix))
        if (!used.contains(app.attribute))
            index.apps.append(app);

    QSet<QString> highlights;
    for (const QJsonValue &section : featured["sections"_L1].toArray())
        for (const QJsonValue &item : section["apps"_L1].toArray())
            highlights.insert(item.toString());

    for (int i = 0; i < index.apps.size(); ++i) {
        App &app = index.apps[i];
        app.featured = highlights.contains(app.flatpak) || highlights.contains(app.attribute);
        app.haystack = simple(QStringList { app.name, app.attribute, app.flatpak, app.summary }.join(u'\n')) + u'\n' + tight(app.name);
        app.kind = kindOf(app);
        app.englishSummary.clear();
        app.englishDescription.clear();
        if (!app.attribute.isEmpty())
            index.byAttribute.insert(app.attribute, i);
        if (!app.flatpak.isEmpty())
            index.byFlatpak.insert(app.flatpak, i);
    }
    for (int i = 0; i < index.apps.size(); ++i) {
        if (const QString parent = index.apps[i].parent; !parent.isEmpty())
            index.editions[parent].append(i);
    }
    return index;
}

// How many letters to add, remove, change or swap between two words. Stops above "most".
int distance(const QString &one, const QString &other, int most)
{
    if (std::abs(one.size() - other.size()) > most)
        return most + 1;
    QList<int> before(other.size() + 1);
    QList<int> last(other.size() + 1);
    QList<int> now(other.size() + 1);
    std::iota(last.begin(), last.end(), 0);
    for (qsizetype i = 1; i <= one.size(); ++i) {
        now[0] = int(i);
        for (qsizetype j = 1; j <= other.size(); ++j) {
            const bool same = one[i - 1] == other[j - 1];
            now[j] = std::min({ last[j] + 1, now[j - 1] + 1, last[j - 1] + !same });
            if (i > 1 && j > 1 && one[i - 1] == other[j - 2] && one[i - 2] == other[j - 1])
                now[j] = std::min(now[j], before[j - 2] + 1);
        }
        if (*std::min_element(now.cbegin(), now.cend()) > most)
            return most + 1;
        before = last;
        last = now;
    }
    return last.last();
}

int score(const App &app, const QString &query, const QStringList &tokens)
{
    for (const QString &token : tokens)
        if (!app.haystack.contains(token))
            return 0;

    const QString name = simple(app.name);
    const QString attribute = app.attribute.toLower();
    const QString together = tight(query);
    int points = 70; // more than what a long name takes away: 0 means not found
    if (name == query || attribute == query || tight(name) == together || tight(attribute) == together)
        points += 1000;
    else if (attribute == query + "-desktop"_L1) // the application itself, before its tools
        points += 600;
    else if (name.startsWith(query) || attribute.startsWith(query))
        points += 400;
    else if (name.contains(u' ' + query) || attribute.contains(u'-' + query))
        points += 250;
    else if (name.contains(query) || attribute.contains(query))
        points += 150;
    else if (tokens.size() > 1 && app.haystack.contains(query))
        points += 60;
    if (!app.flatpak.isEmpty())
        points += 200;
    if (app.featured)
        points += 150;
    return points - std::min<int>(app.name.size(), 60);
}

} // namespace

Catalog::Catalog(const QString &flake, bool flathub, const Channels *channels, QObject *parent)
    : QObject(parent)
    , m_flake(flake)
    , m_channels(channels)
    , m_useFlathub(flathub)
    , m_cache(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
{
    QDir().mkpath(m_cache);

    // Follows an update or another channel. Nix replaces the file, so it is watched again.
    const QString lock = m_flake + u"/flake.lock"_s;
    m_watcher.addPath(lock);
    m_settle.setSingleShot(true);
    m_settle.setInterval(700);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_settle, qOverload<>(&QTimer::start));
    connect(&m_settle, &QTimer::timeout, this, [this, lock] {
        m_watcher.addPath(lock);
        follow();
    });
    connect(m_channels, &Channels::changed, this, &Catalog::follow);
}

// The configuration or the chosen channel moved. A newer version replaces the list quietly,
// another channel empties it first: the old one would show applications that cannot be installed.
void Catalog::follow()
{
    const Channel wanted = m_channels->current();
    if (!m_loaded || wanted.hash == m_channel.hash)
        return;
    if (wanted.name != m_channel.name) {
        ++m_generation;
        m_index = {};
        m_count = 0;
    }
    m_error.clear();
    m_nixReady = false;
    loadNixpkgs();
    emit changed();
}

void Catalog::load()
{
    m_loaded = true;
    m_error.clear();
    if (!m_nixReady)
        loadNixpkgs();
    if (!m_flathubReady)
        loadFlathub();
    emit changed();
}

// Frees the memory while the window is hidden. Everything comes back from the disk.
void Catalog::unload()
{
    m_loaded = false;
    ++m_generation;
    m_nix = {};
    m_flathub = {};
    m_index = {};
    m_count = 0;
    m_nixReady = false;
    m_flathubReady = false;
    emit changed();
}

// Reads the descriptions again in the new language. The old ones stay on screen meanwhile.
void Catalog::translate()
{
    if (!m_loaded)
        return;
    m_translating = true;
    m_nixReady = false;
    m_flathubReady = false;
    load();
}

void Catalog::fail(const QString &message)
{
    m_translating = false;
    m_error = message;
    emit changed();
}

// ---- Sources ---- //

Channel readChannel(const QString &flake)
{
    const QJsonObject lock = readObject(flake + u"/flake.lock"_s);
    const QJsonObject nodes = lock["nodes"_L1].toObject();
    const QString root = lock["root"_L1].toString();
    const QJsonObject inputs = nodes[root]["inputs"_L1].toObject();

    // An input that follows another one is written as a path from the root.
    const auto resolve = [&](const QJsonValue &input) {
        if (!input.isArray())
            return input.toString();
        QString node = root;
        for (const QJsonValue &step : input.toArray())
            node = nodes[node]["inputs"_L1][step.toString()].toString();
        return node;
    };
    const auto isNixpkgs = [&](const QString &node) {
        const QJsonObject original = nodes[node]["original"_L1].toObject();
        return original["repo"_L1].toString().compare("nixpkgs"_L1, Qt::CaseInsensitive) == 0
            || original["id"_L1].toString() == "nixpkgs"_L1
            || original["url"_L1].toString().contains("channels.nixos.org"_L1)
            || original["url"_L1].toString().contains("NixOS/nixpkgs"_L1);
    };

    QString name = inputs.contains("nixpkgs"_L1) ? u"nixpkgs"_s : QString();
    for (auto it = inputs.begin(); name.isEmpty() && it != inputs.end(); ++it)
        if (isNixpkgs(resolve(it.value())))
            name = it.key();
    if (name.isEmpty())
        return {};

    const QJsonObject node = nodes[resolve(inputs[name])].toObject();
    const QJsonObject original = node["original"_L1].toObject();
    Channel channel;
    channel.input = name;
    channel.hash = node["locked"_L1]["narHash"_L1].toString();
    channel.locked = node["locked"_L1].toObject();
    for (const QJsonValue &input : inputs) {
        const QJsonObject other = nodes[resolve(input)].toObject();
        if (other["original"_L1]["repo"_L1].toString() == "home-manager"_L1 || other["original"_L1]["id"_L1].toString() == "home-manager"_L1)
            channel.home = other["locked"_L1].toObject();
    }
    channel.name = original["ref"_L1].toString();
    if (channel.name.isEmpty()) {
        static const QRegularExpression release(u"(nixos|nixpkgs)-(unstable|[0-9]{2}\\.[0-9]{2})(-small|-darwin)?"_s);
        channel.name = release.match(original["url"_L1].toString()).captured();
    }
    return channel;
}

// Lists this version of nixpkgs. The result is kept, with the one of the other channel.
void Catalog::loadNixpkgs()
{
    if (m_channels->waiting())
        return;
    m_channel = m_channels->current();
    if (m_channel.hash.isEmpty()) {
        fail(u"no-nixpkgs"_s);
        return;
    }

    const QString hash = m_channel.hash;
    const auto parse = [this, hash](const QByteArray &json) {
        QtConcurrent::run([json] { return parseNixpkgs(json); }).then(this, [this, hash](const QList<App> &apps) {
            if (hash != m_channel.hash || !m_loaded)
                return;
            if (apps.isEmpty()) {
                fail(u"nixpkgs"_s);
                return;
            }
            m_nix = apps;
            m_nixReady = true;
            rebuild();
        });
    };

    const QString path = m_cache + u"/nixpkgs-"_s
        + QString::fromLatin1(QCryptographicHash::hash(hash.toUtf8(), QCryptographicHash::Sha256).toHex().first(16)) + u".json"_s;
    QFile cached(path);
    if (cached.open(QIODevice::ReadOnly)) {
        parse(cached.readAll());
        return;
    }

    if (m_searched == hash)
        return;
    m_searched = hash;
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process, path, parse, hash](int code) {
        if (m_searched == hash)
            m_searched.clear();
        const QByteArray json = process->readAllStandardOutput();
        process->deleteLater();
        // The channel changed during the search, another one is already running.
        if (hash != m_channel.hash)
            return;
        if (code != 0 || json.size() < 1000) {
            fail(u"nixpkgs"_s);
            return;
        }
        QDir cache(m_cache);
        for (const QString &old : cache.entryList({ u"nixpkgs-*.json"_s }, QDir::Files, QDir::Time).mid(1))
            cache.remove(old);
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(json);
            file.commit();
        }
        parse(json);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            m_searched.clear();
            fail(u"nixpkgs"_s);
        }
    });
    process->start(u"nix"_s,
        { u"--extra-experimental-features"_s, u"nix-command flakes"_s, u"search"_s,
            u"--inputs-from"_s, m_flake, m_channel.input, u"^"_s, u"--json"_s });
}

// The catalogue is downloaded once a day. Without a network, the last one is used.
void Catalog::loadFlathub()
{
    const QString path = m_cache + u"/flathub.xml.gz"_s;
    const auto parse = [this](const QByteArray &data) {
        const QString language = QLocale().name();
        QtConcurrent::run([data, language] { return parseFlathub(gunzip(data), language); }).then(this, [this, language](const QList<App> &apps) {
            if (!m_loaded || language != QLocale().name())
                return;
            if (apps.isEmpty()) {
                fail(u"flathub"_s);
                return;
            }
            m_flathub = apps;
            m_flathubReady = true;
            rebuild();
        });
    };
    const auto cached = [path] {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };

    const QFileInfo info(path);
    if (info.exists() && info.lastModified().secsTo(QDateTime::currentDateTime()) < 86400) {
        parse(cached());
        return;
    }

    if (std::exchange(m_fetching, true))
        return;
    QNetworkRequest request(QUrl(flathubUrl + u"appstream.xml.gz"_s));
    request.setTransferTimeout(30000); // without an answer, the copy of another day
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, path, parse, cached] {
        m_fetching = false;
        reply->deleteLater();
        QByteArray data = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
        if (data.startsWith("\x1f\x8b")) {
            QSaveFile file(path);
            if (file.open(QIODevice::WriteOnly)) {
                file.write(data);
                file.commit();
            }
        } else {
            data = cached();
        }
        if (data.isEmpty())
            fail(u"flathub"_s);
        else
            parse(data);
    });
}

void Catalog::rebuild()
{
    if (m_translating && !(m_nixReady && m_flathubReady))
        return;
    m_translating = false;
    const int generation = ++m_generation;
    QtConcurrent::run([nix = m_nix, flathub = m_flathub] { return buildIndex(nix, flathub); })
        .then(this, [this, generation](const Index &index) {
            if (generation != m_generation)
                return;
            m_index = index;
            m_count = std::count_if(index.apps.begin(), index.apps.end(), [this](const App &app) { return usable(app); });
            // The index is enough now: the memory of the two big files goes back to the system.
            if (m_nixReady && m_flathubReady)
                m_nix = {};
            emit changed();
            QTimer::singleShot(0, this, [] { malloc_trim(0); });
        });
}

// ---- Questions ---- //

QVariantMap Catalog::toMap(const App &app)
{
    return {
        { u"key"_s, app.key },
        { u"name"_s, app.name },
        { u"summary"_s, app.summary },
        { u"icon"_s, app.icon },
        { u"kind"_s, app.kind },
        { u"attribute"_s, app.attribute },
        { u"packageName"_s, app.packageName },
        { u"nixVersion"_s, app.nixVersion },
        { u"flatpak"_s, app.flatpak },
        { u"flatpakVersion"_s, app.flatpakVersion },
        { u"verified"_s, app.verified },
        { u"flathubFirst"_s, app.flathubFirst },
        { u"parent"_s, app.parent },
        { u"edition"_s, app.edition },
    };
}

QVariantList Catalog::search(const QString &text, int limit) const
{
    const QString query = simple(text).simplified();
    if (query.isEmpty())
        return {};
    const QStringList tokens = query.split(u' ');

    QList<std::pair<int, int>> found;
    for (int i = 0; i < m_index.apps.size(); ++i)
        if (const int points = score(m_index.apps[i], query, tokens); points > 0 && usable(m_index.apps[i]))
            found.append({ -points, i });
    // A special edition stays in the page of the usual one, except when the search asks for it: "firefox beta".
    QSet<QString> shown;
    for (const auto &[points, i] : std::as_const(found))
        shown.insert(m_index.apps[i].attribute);
    found.removeIf([&](const std::pair<int, int> &entry) {
        const App &app = m_index.apps[entry.second];
        return !app.parent.isEmpty() && app.attribute.toLower() != query && shown.contains(app.parent);
    });
    const int size = std::min<int>(limit, found.size());
    std::partial_sort(found.begin(), found.begin() + size, found.end());

    QVariantList result;
    for (int i = 0; i < size; ++i)
        result << toMap(m_index.apps[found[i].second]);
    return result;
}

QVariantList Catalog::near(const QString &text, int limit) const
{
    const QString query = tight(simple(text));
    if (query.size() < 4)
        return {};
    int most = query.size() < 6 ? 1 : 2;
    QList<std::pair<int, int>> found;
    for (int i = 0; i < m_index.apps.size(); ++i) {
        const App &app = m_index.apps[i];
        if (!app.parent.isEmpty() || !usable(app))
            continue;
        const int far = std::min(distance(query, tight(simple(app.name)), most), distance(query, tight(app.attribute.toLower()), most));
        // Only the nearest ones, and the most known one first.
        if (far < most)
            found.clear();
        if (far <= most)
            found.append({ -score(app, {}, {}), i });
        most = std::min(most, far);
    }
    std::sort(found.begin(), found.end());
    QVariantList result;
    for (const auto &[points, i] : found.first(std::min<qsizetype>(limit, found.size())))
        result << toMap(m_index.apps[i]);
    return result;
}

QVariantList Catalog::category(const QString &name, int limit) const
{
    QList<const App *> found;
    for (const App &app : m_index.apps)
        if (app.categories.contains(name) && usable(app))
            found.append(&app);
    std::sort(found.begin(), found.end(), [](const App *a, const App *b) {
        if (a->featured != b->featured)
            return a->featured;
        if (a->verified != b->verified)
            return a->verified;
        return a->name.localeAwareCompare(b->name) < 0;
    });

    // Only Flathub sorts its applications. Without it, the chosen ones.
    if (found.isEmpty() && !m_flathubReady) {
        static const QHash<QString, QString> titles { { u"WebBrowser"_s, u"browsers"_s }, { u"InstantMessaging"_s, u"chat"_s }, { u"Game"_s, u"games"_s },
            { u"Audio"_s, u"music"_s }, { u"Video"_s, u"video"_s }, { u"Graphics"_s, u"creation"_s }, { u"Office"_s, u"office"_s }, { u"Utility"_s, u"tools"_s } };
        for (const QVariant &section : featured())
            if (section.toMap()[u"title"_s] == titles.value(name))
                return section.toMap()[u"apps"_s].toList();
    }

    QVariantList result;
    for (const App *app : found.first(std::min<int>(limit, found.size())))
        result << toMap(*app);
    return result;
}

QVariantList Catalog::featured() const
{
    QVariantList result;
    const QJsonObject data = readObject(u":/qt/qml/NihilityCenter/data/featured.json"_s);
    const QJsonObject known = readObject(u":/qt/qml/NihilityCenter/data/matches.json"_s);
    for (const QJsonValue &section : data["sections"_L1].toArray()) {
        QVariantList apps;
        for (const QJsonValue &item : section["apps"_L1].toArray()) {
            const QString id = item.toString();
            int index = m_index.byFlatpak.value(id, m_index.byAttribute.value(id, -1));
            // Without Flathub, the same application of nixpkgs.
            if (index < 0 && !m_flathubReady)
                index = m_index.byAttribute.value(known.contains(id) ? known[id].toString() : id.section(u'.', -1).toLower(), -1);
            if (index >= 0 && usable(m_index.apps[index]))
                apps << toMap(m_index.apps[index]);
        }
        if (!apps.isEmpty())
            result << QVariantMap { { u"title"_s, section["title"_L1].toString() }, { u"apps"_s, apps } };
    }
    return result;
}

int Catalog::find(const QString &key) const
{
    const QString id = key.section(u':', 1);
    return key.startsWith("nix:"_L1) ? m_index.byAttribute.value(id, -1) : m_index.byFlatpak.value(id, -1);
}

QVariantMap Catalog::app(const QString &key) const
{
    const int index = find(key);
    if (index < 0) {
        // Still shown when a source is missing or no longer has it.
        const QString id = key.section(u':', 1);
        const bool nix = key.startsWith("nix:"_L1);
        return { { u"key"_s, key }, { u"name"_s, id }, { u"summary"_s, QString() }, { u"icon"_s, QString() },
            { u"attribute"_s, nix ? id : QString() }, { u"packageName"_s, id }, { u"flatpak"_s, nix ? QString() : id },
            { u"nixVersion"_s, QString() }, { u"flatpakVersion"_s, QString() }, { u"verified"_s, false },
            { u"description"_s, QString() }, { u"developer"_s, QString() }, { u"homepage"_s, QString() },
            { u"screenshots"_s, QStringList() },
            { u"kind"_s, u"package"_s }, { u"missing"_s, nix ? m_nixReady : m_flathubReady } };
    }
    const App &app = m_index.apps[index];
    QVariantMap map = toMap(app);
    map.insert(u"description"_s, app.description);
    map.insert(u"developer"_s, app.developer);
    map.insert(u"homepage"_s, app.homepage);
    map.insert(u"screenshots"_s, app.screenshots);
    QVariantList editions;
    for (const bool parts : { false, true }) // the technical pieces at the end
        for (const int i : m_index.editions.value(app.attribute))
            if ((m_index.apps[i].edition == "parts"_L1) == parts)
                editions << toMap(m_index.apps[i]);
    map.insert(u"editions"_s, editions);
    return map;
}

QString Catalog::dumpMatches() const
{
    QString text;
    for (const App &app : m_index.apps)
        if (!app.flatpak.isEmpty() && !app.attribute.isEmpty())
            text += QStringList { app.flatpak, app.attribute, app.summary }.join(u'\t') + u'\n';
    return text;
}
