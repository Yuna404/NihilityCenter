#include "nixerror.h"

#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

using Regex = QRegularExpression;

// "firefox> cc: error: ..." is what a package says while it is built, "       > cc: error: ..." when Nix repeats the end of it.
const Regex builder(u"^\\s*[^\\s>]*> "_s);

// The lines of Nix itself. A warning is not the reason: Nix tried again, or went on.
QString ownLines(const QString &log)
{
    QStringList lines = log.split(u'\n');
    lines.removeIf([](const QString &line) { return line.contains("warning:"_L1) || line.contains(builder); });
    return lines.join(u'\n');
}

bool saysError(const QString &log)
{
    static const Regex error(u"^\\s*error:"_s, Regex::MultilineOption | Regex::CaseInsensitiveOption);
    return log.contains(error);
}

// "/nix/store/...-firefox-140.0.drv" gives "firefox-140.0"
QString package(const QString &path)
{
    return path.section(u'/', -1).mid(33).remove(Regex(u"\\.drv$"_s));
}

QString placeIn(const QString &text, const NixError::Mine &mine)
{
    static const Regex file(u"(/nix/store/[a-z0-9]{32}-source/([^\\s:'»]+\\.nix))(?::(\\d+))?"_s);
    if (mine)
        for (const QRegularExpressionMatch &match : file.globalMatch(text))
            if (mine(match.captured(1), match.captured(2)))
                return match.captured(2) + (match.captured(3).isEmpty() ? QString() : u':' + match.captured(3));
    return {};
}

} // namespace

QString NixError::lastTry(const QString &log, bool activation)
{
    // The store writes such a line before each step.
    static const Regex step(u"^nihility-center: .*$"_s, Regex::MultilineOption);
    const QStringList tries = log.split(step);
    if (!activation)
        for (auto it = tries.crbegin(); it != tries.crend(); ++it)
            if (saysError(*it))
                return it->trimmed();
    return tries.last().trimmed();
}

NixError::Cause NixError::find(const QString &log, const Mine &mine)
{
    const QString own = ownLines(log);
    const auto has = [](const QString &text, const char *pattern) { return text.contains(Regex(QString::fromUtf8(pattern), Regex::CaseInsensitiveOption)); };
    const auto first = [&own](const char *pattern) { return Regex(QString::fromUtf8(pattern)).match(own); };

    // ---- This computer ---- //
    if (has(log, "(/boot|/efi)\\b.*No space left on device|No space left on device.*(/boot|/efi)\\b"))
        return { u"boot"_s, {}, {} };
    if (has(log, "No space left on device|Disk quota exceeded|not enough free space"))
        return { u"space"_s, {}, {} };
    if (has(own, "cannot connect to socket at|cannot connect to daemon"))
        return { u"daemon"_s, {}, {} };

    // ---- The configuration ---- //
    if (const auto match = first("error: Path '([^']+)' in the repository .* is not tracked by Git"); match.hasMatch())
        return { u"git"_s, match.captured(1), {} };
    if (const auto match = first("(?:Refusing to evaluate package|error: Package) ['‘]([^'’]+)['’]([\\s\\S]{0,600})"); match.hasMatch()) {
        const QString why = match.captured(2);
        const QString key = has(why, "unfree") ? u"unfree"_s : has(why, "insecure|vulnerabilit") ? u"insecure"_s
            : has(why, "not available on|unsupported|hostPlatform") ? u"platform"_s : has(why, "broken") ? u"broken"_s : QString();
        if (!key.isEmpty())
            return { key, match.captured(1), {} };
    }
    static const std::pair<const char *, const char *> mistakes[] {
        { "syntax", "error: (?:syntax error|path has a trailing slash|unexpected end of file)()" },
        { "missing", "error: (?:undefined variable|attribute) '([^']+)'(?: missing|\\s*$|\\s*\\n)" },
        { "option", "The option [`']([^']+)' does not exist" },
        { "conflict", "The option [`']([^']+)' (?:has conflicting definition values|is defined multiple times)" },
        { "type", "definition for option [`']([^']+)' is not of type" },
        { "loop", "error: infinite recursion encountered()" },
    };
    for (const auto &[key, pattern] : mistakes)
        if (const auto match = first(pattern); match.hasMatch())
            return { QString::fromLatin1(key), match.captured(1), placeIn(own.sliced(match.capturedStart()), mine) };
    if (const auto match = first("Failed assertions:\\s*\\n\\s*- ([^\\n]+)"); match.hasMatch())
        return { u"rule"_s, match.captured(1).trimmed(), {} };
    if (has(log, "contain a conflicting subpath|collision between [`']"))
        return { u"collision"_s, {}, {} };

    // ---- The downloads ---- //
    if (const auto match = first("hash mismatch in fixed-output derivation '([^']+)'"); match.hasMatch())
        return { u"hash"_s, package(match.captured(1)), {} };
    if (has(own, "HTTP error 429|rate limit|github\\.com[^\\n]*HTTP error 403"))
        return { u"limit"_s, {}, {} };
    if (has(own, "HTTP error (404|410)"))
        return { u"gone"_s, {}, {} };
    if (has(own, "HTTP error 5\\d\\d"))
        return { u"server"_s, {}, {} };
    if (has(own, "could not resolve host|couldn't connect to server|could not connect to server|failed to connect to|timeout was reached|connection (refused|reset|timed out)|network is unreachable|temporary failure in name resolution"))
        return { u"network"_s, {}, {} };

    // ---- A package ---- //
    if (has(log, "out of memory|cannot allocate memory|std::bad_alloc|killed by signal 9|failed due to signal 9"))
        return { u"memory"_s, {}, {} };
    if (const auto match = first("Cannot build '([^']+)'\\.\\s+Reason: builder failed|builder for '([^']+)' failed"); match.hasMatch())
        return { u"build"_s, package(match.captured(1) + match.captured(2)), {} };
    return {};
}

QString NixError::excerpt(const QString &log)
{
    const qsizetype most = 6000;
    const QStringList lines = log.split(u'\n');
    // A few lines before the first error: they say what was going on.
    qsizetype start = 0;
    while (start < lines.size() && (!saysError(lines[start]) || lines[start].contains("warning:"_L1)))
        ++start;
    const QString text = start < lines.size() ? lines.sliced(std::max<qsizetype>(0, start - 15)).join(u'\n').trimmed() : log.trimmed().right(most);
    return text.size() <= most ? text : text.first(most / 3) + u"\n[...]\n"_s + text.last(most * 2 / 3);
}

QString NixError::clean(const QString &text, const QStringList &names)
{
    static const QString secretWord = u"(?:passw(?:or)?d|passphrase|token|secret|api[_-]?key|private[_-]?key|shared[_-]?key|psk)"_s;
    static const std::pair<Regex, QString> rules[] {
        { Regex(u"-----BEGIN [A-Z ]*PRIVATE KEY-----[\\s\\S]*?(-----END [A-Z ]*PRIVATE KEY-----|$)"_s), u"[secret]"_s },
        { Regex(u"(://)[^/\\s@]+@"_s), u"\\1[secret]@"_s },
        { Regex(u"([?&][\\w-]*(?:token|key|sig|signature|secret|password|auth)[\\w-]*=)[^&\\s'\"]+"_s, Regex::CaseInsensitiveOption), u"\\1[secret]"_s },
        { Regex(u"\\b(gh[a-z]_|github_pat_|glpat-|sk-|xox[a-z]-|AKIA|eyJ)[\\w.-]{12,}"_s), u"[secret]"_s },
        { Regex(u"\\b(bearer|basic)\\s+[\\w.+/=-]{8,}"_s, Regex::CaseInsensitiveOption), u"\\1 [secret]"_s },
        // password = lib.mkForce "..."; api_key: ... but not a file, "secrets.nix:12:3". All that follows on the line goes, then the lines of the same value that Nix shows ("  12|   ...").
        { Regex(u"(?<![?&\\w.-])([\\w.'-]*"_s + secretWord + u"(?![\\w.'-]*\\.[a-z+]{1,4}:\\d+:)[\\w.'-]*[\"']?\\s*[=:](?!=)[ \\t]*)(?:(?:(?!'')[^\\n])*+''(?:(?!'')[^\\n])*+(?:\\n\\s*\\d*\\|(?:(?!'')[^\\n])*+)*|[^\\n;]*(?:\\n\\s*\\d*\\|[^\\n;]*)*)[^\\n]*"_s, Regex::CaseInsensitiveOption), u"\\1[secret]"_s },
        { Regex(u"[\\w.+-]+@[\\w-]+(?:\\.[\\w-]+)*\\.[a-z]{2,}\\b"_s, Regex::CaseInsensitiveOption), u"[mail]"_s },
        { Regex(u"/home/[^/\\s'\":»]+"_s), u"~"_s },
        // An address of the network, or of a card. Not the version of a package: "chromium-1.2.3.4".
        { Regex(u"(?<![\\w.-])(?:(?:25[0-5]|2[0-4]\\d|1?\\d?\\d)\\.){3}(?:25[0-5]|2[0-4]\\d|1?\\d?\\d)(?![\\w.-]*\\w)"_s), u"[address]"_s },
        { Regex(u"(?<![\\w:])(?:[0-9a-f]{0,4}:){3,7}[0-9a-f]{1,4}(?![\\w:])"_s, Regex::CaseInsensitiveOption), u"[address]"_s },
        { Regex(u"(?<![\\w:.])(?=::1(?![\\w:])|[23][0-9a-f]{3}:|f[cd][0-9a-f]{2}:|fe[89ab][0-9a-f]:)[0-9a-f]{0,4}(?::[0-9a-f]{1,4}){0,6}::(?:[0-9a-f]{1,4}(?::[0-9a-f]{1,4})*)?(?![\\w:])"_s, Regex::CaseInsensitiveOption), u"[address]"_s },
    };
    QString result = text;
    // An error about the option of a password shows the values it got, each one further to the right than its "- In".
    static const Regex option(u"option [`'][^'\\n]*"_s, Regex::CaseInsensitiveOption);
    static const Regex secret(secretWord, Regex::CaseInsensitiveOption);
    static const Regex value(u"^(\\s*)- In [`'][^'\\n]*'"_s);
    if (result.contains(option)) {
        QStringList kept;
        bool hiding = false;
        qsizetype deep = -1; // of the value that is being hidden
        for (const QString &line : result.split(u'\n')) {
            const qsizetype indent = std::ranges::find_if_not(line, [](QChar letter) { return letter.isSpace(); }) - line.begin();
            if (deep >= 0 && (indent > deep || indent == line.size()))
                continue;
            deep = -1;
            if (const auto match = option.match(line); match.hasMatch())
                hiding = match.captured().contains(secret);
            else if (line.contains("error:"_L1))
                hiding = false;
            if (const auto match = value.match(line); hiding && match.hasMatch()) {
                kept << match.captured() + u": [secret]"_s;
                deep = match.capturedLength(1);
            } else {
                kept << line;
            }
        }
        result = kept.join(u'\n');
    }
    for (const auto &[pattern, other] : rules)
        result.replace(pattern, other);
    // These names are also words of NixOS: hiding them would hide the error.
    static const QStringList common { u"root"_s, u"nix"_s, u"nixos"_s, u"user"_s, u"nihility"_s, u"nihilityos"_s, u"localhost"_s, u"default"_s };
    for (const QString &name : names)
        if (name.size() > 1 && !common.contains(name, Qt::CaseInsensitive))
            result.replace(Regex(u"(?<![\\p{L}\\d])"_s + Regex::escape(name) + u"(?![\\p{L}\\d])"_s, Regex::CaseInsensitiveOption | Regex::UseUnicodePropertiesOption), u"[name]"_s);
    return result;
}
