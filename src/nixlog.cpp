#include "nixlog.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>
#include <numeric>

using namespace Qt::StringLiterals;

namespace {

// The numbers of Nix, from its logging.hh.
enum Activity { CopyPath = 100, FileTransfer = 101, CopyPaths = 103, Builds = 104, Build = 105, FetchTree = 112 };
enum Result { BuildLogLine = 101, Progress = 105 };

} // namespace

QByteArray NixLog::read(const QByteArray &data)
{
    m_rest += data;
    QByteArray text;
    qsizetype start = 0;
    for (qsizetype end; (end = m_rest.indexOf('\n', start)) >= 0; start = end + 1)
        text += line(m_rest.sliced(start, end - start));
    m_rest.remove(0, start);
    if (!m_planned)
        return text;
    // It never goes back, and only the end of the build gives 100.
    const double done = m_copied + m_built + std::accumulate(m_parts.cbegin(), m_parts.cend(), 0.0);
    m_percent = std::max(m_percent, std::min(99, int(100 * done / std::max(1, m_copies + m_builds))));
    return text;
}

QVariantMap NixLog::progress() const
{
    return { { u"percent"_s, m_planned ? m_percent : -1 }, { u"copied"_s, std::min(m_copied, m_copies) }, { u"copies"_s, m_copies },
        { u"built"_s, std::min(m_built, m_builds) }, { u"builds"_s, m_builds }, { u"download"_s, m_download } };
}

QByteArray NixLog::line(const QByteArray &line)
{
    if (!line.startsWith("@nix "))
        return line + '\n';
    const QJsonObject entry = QJsonDocument::fromJson(line.sliced(5)).object();
    const QString action = entry["action"_L1].toString();
    if (action == "msg"_L1) {
        const QString text = entry["msg"_L1].toString();
        plan(text);
        return text.toUtf8() + '\n';
    }
    const qint64 id = entry["id"_L1].toInteger();
    const int type = entry["type"_L1].toInt();
    const QJsonArray fields = entry["fields"_L1].toArray();
    if (action == "start"_L1) {
        m_kinds[id] = type;
        if (type == CopyPath)
            m_parts[id] = 0;
        // "/nix/store/...-firefox-140.0.drv" gives "firefox-140.0"
        if (type == Build)
            m_names[id] = fields[0].toString().section(u'/', 3).mid(33).remove(QRegularExpression(u"\\.drv$"_s));
        const QString text = entry["text"_L1].toString();
        // Each package that is copied is also a file that is downloaded: one line is enough.
        const bool shown = type == CopyPath || type == Build || type == FetchTree || (type == FileTransfer && !m_planned);
        return shown && !text.isEmpty() ? text.toUtf8() + '\n' : QByteArray();
    }
    if (action == "stop"_L1) {
        m_kinds.remove(id);
        m_names.remove(id);
        m_parts.remove(id);
        return {};
    }
    if (type == BuildLogLine)
        return (m_names.value(id) + u"> "_s + fields[0].toString()).toUtf8() + '\n';
    if (type != Progress)
        return {};
    switch (m_kinds.value(id)) {
    case CopyPaths: m_copied = std::max(m_copied, fields[0].toInt()); break;
    case Builds: m_built = std::max(m_built, fields[0].toInt()); break;
    case CopyPath:
        if (const double size = fields[1].toDouble(); size > 0)
            m_parts[id] = std::min(1.0, fields[0].toDouble() / size);
        break;
    }
    return {};
}

// Said once, before the first download: "these 3 paths will be fetched (11.1 MiB download, 61.1 MiB unpacked):"
void NixLog::plan(const QString &text)
{
    static const QRegularExpression builds(u"^th(?:is|ese (\\d+)) derivations? will be built"_s);
    static const QRegularExpression copies(u"^th(?:is|ese (\\d+)) paths? will be fetched(?: \\(([\\d.]+ [KMGT]?i?B) download)?"_s);
    const auto count = [](const QRegularExpressionMatch &match) { return match.captured(1).isEmpty() ? 1 : match.captured(1).toInt(); };
    if (const auto match = builds.match(text); match.hasMatch()) {
        m_builds = count(match);
        m_planned = true;
    } else if (const auto match = copies.match(text); match.hasMatch()) {
        m_copies = count(match);
        m_download = match.captured(2);
        m_planned = true;
    }
}
