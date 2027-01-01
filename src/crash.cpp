#include "crash.h"

#include "configtext.h"
#include "nixerror.h"
#include "protons.h"
#include "shaders.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>
#include <QtConcurrent>

#include <pwd.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

QVariantMap cause(const QString &key, const QString &subject = {}, double when = 0)
{
    return { { u"key"_s, key }, { u"subject"_s, subject }, { u"when"_s, when } };
}

QByteArray ask(const QString &program, const QStringList &arguments)
{
    QProcess process;
    process.start(program, arguments, QIODevice::ReadOnly);
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    return process.readAllStandardOutput();
}

// A log that we put aside once read, so that the home folder stays tidy.
QString kept(const QString &id)
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/steam-"_s + id + u".log"_s;
}

// Where Proton writes it.
QString written(const QString &id)
{
    return QDir::homePath() + u"/steam-"_s + id + u".log"_s;
}

// It can weigh hundreds of megabytes: what stops a game is at the start or at the end.
QString ends(const QString &path)
{
    constexpr qint64 part = 4 * 1024 * 1024;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QByteArray text = file.read(part);
    if (file.size() > 2 * part) {
        file.seek(file.size() - part);
        text += '\n';
    }
    return QString::fromUtf8(text + file.readAll());
}

// The name of a program, without its folder. Not "-f" nor "1920".
bool bare(const QString &word)
{
    static const QRegularExpression shape(u"^[A-Za-z][A-Za-z0-9._-]*$"_s);
    return shape.match(word).hasMatch();
}

} // namespace

// ---- The log of Proton ---- //

QVariantList Crash::readLog(const QString &text)
{
    QVariantList list;
    const auto has = [&text](const auto &...one) { return (text.contains(one) || ...); };

    // A file is often missed without harm: only the ones without which a program of the game did not start.
    static const QRegularExpression failed(u"Importing dlls for L\"([^\"]+\\.exe)\" failed, status c0000135"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression needed(u"Library ([^\\s\"]+) \\(which is needed by L\"([^\"]+)\"\\) not found"_s);
    QStringList stopped;
    for (auto it = failed.globalMatch(text); it.hasNext();)
        stopped << it.next().captured(1).toLower();
    QStringList files;
    if (!stopped.isEmpty())
        for (auto it = needed.globalMatch(text); it.hasNext();) {
            const QRegularExpressionMatch match = it.next();
            if (const QString file = match.captured(1); !files.contains(file, Qt::CaseInsensitive) && (stopped.contains(match.captured(2).toLower()) || match.captured(2).endsWith(".dll"_L1, Qt::CaseInsensitive)))
                files << file;
        }
    if (!stopped.isEmpty())
        list << cause(u"file"_s, files.mid(0, 3).join(u", "_s));

    if (has("No space left on device"_L1))
        list << cause(u"full"_s);
    if (has("Failed to create Vulkan instance"_L1, "Failed to enumerate adapters"_L1, "Failed to create Vulkan device"_L1, "No adapters found"_L1, "Failed to initialize DXVK"_L1))
        list << cause(u"driver"_s);
    if (has("VK_ERROR_OUT_OF_DEVICE_MEMORY"_L1, "DxvkMemoryAllocator: Memory allocation failed"_L1))
        list << cause(u"video"_s);
    if (has("VK_ERROR_DEVICE_LOST"_L1, "GPU likely hung"_L1))
        list << cause(u"gpu"_s);
    // The last words of a program that Wine gives up on.
    static const QRegularExpression gone(u"wine: Unhandled (page fault|exception)"_s);
    if (list.isEmpty() && text.contains(gone))
        list << cause(u"itself"_s);
    return list;
}

QString Crash::excerpt(const QString &text)
{
    static const QRegularExpression useful(u"^(Proton: |Command: |Options: |Kernel: )|:err:|^err: |wine: |Unhandled|VK_ERROR|DXVK: v|vkd3d-proton - applicationVersion|No space left"_s);
    QStringList lines;
    for (const QString &line : text.split(u'\n'))
        // The same line can come back thousands of times, only its time changes.
        if (const QString short_ = line.section(u':', line.size() > 0 && line[0].isDigit() ? 3 : 0).left(300); line.contains(useful) && !lines.contains(short_))
            lines << short_;
    if (lines.size() > 60)
        lines = lines.first(20) + QStringList { u"[...]"_s } + lines.last(40);
    return lines.join(u'\n');
}

// ---- What the system wrote ---- //

QVariantList Crash::readJournal(const QByteArray &lines)
{
    static const QRegularExpression memory(u"Killed process \\d+ \\(([^)]+)\\)|^sending SIG(?:TERM|KILL) to process \\d+ uid \\d+ \"([^\"]+)\""_s);
    static const QRegularExpression graphics(u"amdgpu.*(ring \\S+ timeout|GPU reset begin)|NVRM: Xid|GPU HANG"_s);
    // The last time of each one is enough.
    QVariantMap closed;
    QVariantMap reset;
    for (const QByteArray &line : lines.split('\n')) {
        const QJsonObject entry = QJsonDocument::fromJson(line).object();
        const QString message = entry["MESSAGE"_L1].toString();
        const double when = std::floor(entry["__REALTIME_TIMESTAMP"_L1].toString().toDouble() / 1000);
        if (const QRegularExpressionMatch match = memory.match(message); match.hasMatch() && when >= closed[u"when"_s].toDouble())
            closed = cause(u"memory"_s, match.captured(1) + match.captured(2), when);
        else if (message.contains(graphics) && when >= reset[u"when"_s].toDouble())
            reset = cause(u"gpu"_s, {}, when);
    }
    QVariantList list;
    for (const QVariantMap &one : { closed, reset })
        if (!one.isEmpty())
            list << one;
    return list;
}

QVariantList Crash::readDumps(const QByteArray &json, const QString &folder)
{
    QVariantMap last;
    for (const QJsonValue &one : QJsonDocument::fromJson(json).array())
        if (const double when = std::floor(one["time"_L1].toDouble() / 1000); !folder.isEmpty() && one["exe"_L1].toString().startsWith(folder + u'/') && when >= last[u"when"_s].toDouble())
            last = cause(u"itself"_s, {}, when);
    return last.isEmpty() ? QVariantList() : QVariantList { last };
}

// ---- Launch options ---- //

QString Crash::launchOptions(const QString &text, const QString &id)
{
    // Other parts of the file are named after the games too: all of them are looked at.
    const QRegularExpression start(u"\"%1\"\\s*\\{"_s.arg(QRegularExpression::escape(id)));
    static const QRegularExpression piece(u"\"((?:[^\"\\\\]|\\\\.)*)\"|[{}]"_s);
    for (auto it = start.globalMatch(text); it.hasNext();) {
        int depth = 1;
        QString name;
        for (auto inside = piece.globalMatch(text, it.next().capturedEnd()); inside.hasNext() && depth > 0;) {
            const QRegularExpressionMatch match = inside.next();
            if (match.capturedView() == "{"_L1 || match.capturedView() == "}"_L1) {
                depth += match.capturedView() == "{"_L1 ? 1 : -1;
                name.clear();
            } else if (depth == 1 && name.compare("LaunchOptions"_L1, Qt::CaseInsensitive) == 0) {
                return match.captured(1).replace(u"\\\""_s, u"\""_s).replace(u"\\\\"_s, u"\\"_s);
            } else {
                name = name.isEmpty() ? match.captured(1) : QString();
            }
        }
    }
    return {};
}

QStringList Crash::missing(const QString &options, const std::function<bool(const QString &)> &there)
{
    // Without %command%, they are words for the game itself.
    const qsizetype end = options.indexOf("%command%"_L1);
    QStringList list;
    if (end < 0)
        return list;
    static const QRegularExpression variable(u"^[A-Za-z_][A-Za-z0-9_]*="_s);
    bool program = true; // the next word can be one: after the variables, another program, or "--"
    for (const QString &word : QProcess::splitCommand(options.first(end))) {
        if (variable.match(word).hasMatch())
            continue;
        if (word == "--"_L1) {
            program = true;
            continue;
        }
        if (program && bare(word)) {
            if (!there(word) && !list.contains(word))
                list << word;
            // These ones are followed by another program at once, the others can have words of their own.
            program = QStringList { u"gamemoderun"_s, u"mangohud"_s, u"env"_s, u"prime-run"_s, u"obs-gamecapture"_s, u"game-performance"_s }.contains(word);
        } else {
            program = false;
        }
    }
    return list;
}

// ---- All together ---- //

namespace {

QVariantList lookAt(const QString &id, const QString &log)
{
    QVariantList list;
    const QString steam = Protons::steamFolder();

    // The launch options, often copied from the internet.
    for (const QString &person : QDir(steam + u"/userdata"_s).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (const QStringList names = Crash::missing(Crash::launchOptions(ConfigText::readText(steam + u"/userdata/"_s + person + u"/config/localconfig.vdf"_s), id),
                [](const QString &program) { return !QStandardPaths::findExecutable(program).isEmpty(); });
            !names.isEmpty())
            list << cause(u"option"_s, names.join(u", "_s));

    // Where the game is.
    QString folder;
    static const QRegularExpression place(u"\"installdir\"\\s*\"([^\"]+)\""_s);
    for (const QString &library : Shaders::libraries())
        if (const QString file = library + u"/appmanifest_"_s + id + u".acf"_s; QFile::exists(file)) {
            folder = library + u"/common/"_s + place.match(ConfigText::readText(file)).captured(1);
            QStorageInfo disk(library);
            if (disk.isValid() && disk.bytesAvailable() < 1'000'000'000)
                list << cause(u"full"_s);
            if (const QByteArray type = disk.fileSystemType(); type.startsWith("ntfs") || type == "fuseblk" || type == "exfat" || type == "vfat")
                list << cause(u"windows"_s);
            break;
        }

    list << Crash::readLog(ends(log));
    // "+" is "or" between two fields. The time of a day is enough: the person just had the crash.
    list << Crash::readJournal(ask(u"journalctl"_s, { u"--since=-1day"_s, u"--output=json"_s, u"--output-fields=MESSAGE"_s, u"--lines=200"_s, u"--quiet"_s,
        u"--grep=Killed process|^sending SIG|ring .* timeout|GPU reset begin|NVRM: Xid|GPU HANG"_s, u"--case-sensitive=yes"_s, u"_TRANSPORT=kernel"_s, u"+"_s, u"SYSLOG_IDENTIFIER=earlyoom"_s }));
    if (!QStandardPaths::findExecutable(u"coredumpctl"_s).isEmpty())
        list << Crash::readDumps(ask(u"coredumpctl"_s, { u"list"_s, u"--json=short"_s, u"--since=-1day"_s }), folder);

    if (!folder.isEmpty())
        for (const QString &name : { u"EasyAntiCheat"_s, u"EasyAntiCheat_EOS"_s, u"BattlEye"_s }) {
            bool there = QFileInfo(folder + u'/' + name).isDir();
            // Unreal and Unity games put it one or two folders deeper.
            for (const QString &inner : QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                there = there || QFileInfo(folder + u'/' + inner + u'/' + name).isDir() || QFileInfo(folder + u'/' + inner + u"/Binaries/Win64/"_s + name).isDir();
            if (there) {
                list << cause(u"cheat"_s, name.startsWith(u'E') ? u"Easy Anti-Cheat"_s : name);
                break;
            }
        }

    // The same cause can come from the log and from the system: the first one, with the time of the other.
    QVariantList alone;
    for (const QVariant &one : std::as_const(list)) {
        const QVariantMap next = one.toMap();
        const auto same = std::ranges::find_if(alone, [&next](const QVariant &other) { return other.toMap()[u"key"_s] == next[u"key"_s]; });
        if (same == alone.end())
            alone << next;
        else if (next[u"when"_s].toDouble() > 0)
            *same = next;
    }
    return alone;
}

} // namespace

void Crash::look(const QString &id)
{
    static const QRegularExpression number(u"^[1-9]\\d*$"_s);
    if (!number.match(id).hasMatch() || (m_state == "looking"_L1 && m_game == id))
        return;
    // Once the game is closed, its log goes out of the home folder.
    if (over(id)) {
        QDir().mkpath(QFileInfo(kept(id)).path());
        QFile::remove(kept(id));
        QFile::rename(written(id), kept(id));
    }
    const QString log = QFile::exists(written(id)) ? written(id) : kept(id);
    m_game = id;
    m_state = u"looking"_s;
    m_found.clear();
    m_log = QFile::exists(log) ? double(QFileInfo(log).lastModified().toMSecsSinceEpoch()) : 0;
    emit changed();
    QtConcurrent::run(lookAt, id, log).then(this, [this, id](const QVariantList &list) {
        if (m_game != id)
            return; // another game was asked meanwhile
        m_found = list;
        m_state = u"done"_s;
        emit changed();
    });
}

void Crash::forget(const QString &id)
{
    QFile::remove(kept(id));
    if (QFile::exists(written(id)))
        QFile::rename(written(id), kept(id) + u".old"_s) || QFile::remove(written(id));
    if (m_game == id) {
        m_log = 0;
        emit changed();
    }
}

bool Crash::over(const QString &id) const
{
    return QFile::exists(written(id)) && !Shaders::gameRuns();
}

void Crash::copy(const QString &name, const QString &shown) const
{
    QStringList names { qEnvironmentVariable("USER"), QSysInfo::machineHostName() };
    if (const passwd *person = ::getpwuid(::getuid()))
        names << QString::fromLocal8Bit(person->pw_name) << QString::fromLocal8Bit(person->pw_gecos).section(u',', 0, 0).split(u' ');
    const QString version = ConfigText::readText(u"/run/current-system/nixos-version"_s).trimmed();
    QString text = name + u" (Steam "_s + m_game + u")\nNixOS: "_s + version + u"\nLinux: "_s + QSysInfo::kernelVersion() + u"\n\n"_s + shown.trimmed() + u'\n';
    if (const QString log = excerpt(ends(kept(m_game))); !log.isEmpty())
        text += u"\n```\n"_s + log + u"\n```\n"_s;
    QGuiApplication::clipboard()->setText(NixError::clean(text, names));
}
