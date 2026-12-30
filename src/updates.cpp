#include "updates.h"

#include <QFile>
#include <QJsonDocument>
#include <QProcess>
#include <QSet>

using namespace Qt::StringLiterals;

Updates::Updates(const QString &flake, QObject *parent)
    : QObject(parent)
    , m_flake(flake)
    , m_available(!source().isEmpty())
{
}

QJsonObject Updates::source() const
{
    QFile file(m_flake + u"/flake.lock"_s);
    if (m_flake.isEmpty() || !file.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject lock = QJsonDocument::fromJson(file.readAll()).object();
    const QJsonObject nodes = lock["nodes"_L1].toObject();
    // A list instead of a name means that it follows another input.
    const QString node = nodes[lock["root"_L1].toString()]["inputs"_L1]["nihilityos"_L1].toString();
    return nodes[node].toObject();
}

// Nix downloads the newest version and reads its changelog. Nothing of the configuration changes.
void Updates::check()
{
    const QJsonObject source = this->source();
    if (m_process || source.isEmpty())
        return;
    m_state = u"checking"_s;
    emit changed();

    m_process = new QProcess(this);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const auto &[name, part] : { std::pair(u"NIHILITY_NOW"_s, u"locked"_s), std::pair(u"NIHILITY_NEXT"_s, u"original"_s) })
        environment.insert(name, QString::fromUtf8(QJsonDocument(source[part].toObject()).toJson(QJsonDocument::Compact)));
    m_process->setProcessEnvironment(environment);
    const auto end = [this](const QByteArray &answer) {
        m_process->deleteLater();
        m_process = nullptr;
        finish(answer);
    };
    connect(m_process, &QProcess::finished, this, [this, end](int code) { end(code == 0 ? m_process->readAllStandardOutput() : QByteArray()); });
    connect(m_process, &QProcess::errorOccurred, this, [end](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end({});
    });
    const QString question = u"let read = name: let source = fetchTree (removeAttrs (builtins.fromJSON (builtins.getEnv name)) [ \"dir\" ]); "
                             "file = source.outPath + \"/CHANGELOG.md\"; in { id = source.rev or source.narHash; date = source.lastModified or 0; "
                             "text = if builtins.pathExists file then builtins.readFile file else \"\"; }; "
                             "in { now = read \"NIHILITY_NOW\"; next = read \"NIHILITY_NEXT\"; }"_s;
    m_process->start(u"nix"_s, { u"--extra-experimental-features"_s, u"nix-command flakes"_s, u"eval"_s, u"--impure"_s, u"--refresh"_s, u"--json"_s, u"--expr"_s, question });
}

void Updates::finish(const QByteArray &answer)
{
    const QJsonObject found = QJsonDocument::fromJson(answer).object();
    const QJsonObject now = found["now"_L1].toObject();
    const QJsonObject next = found["next"_L1].toObject();
    m_state = next.isEmpty() ? u"failed"_s : u"ready"_s;
    if (!next.isEmpty()) {
        m_fresh = now["id"_L1] != next["id"_L1];
        m_installed = now["date"_L1].toInteger();
        m_newest = next["date"_L1].toInteger();
        m_changelog = read(next["text"_L1].toString(), now["text"_L1].toString());
    }
    emit changed();
}

// "## " starts a version, "- " a point. The rest is plain text.
QVariantList Updates::read(const QString &text, const QString &installed)
{
    QSet<QString> known;
    for (const QString &line : installed.split(u'\n'))
        if (line.startsWith("## "_L1))
            known.insert(line.mid(3).trimmed());

    QVariantList parts;
    QString title;
    QVariantList lines;
    const auto close = [&] {
        if (!title.isEmpty())
            parts << QVariantMap { { u"title"_s, title }, { u"lines"_s, lines }, { u"fresh"_s, !known.contains(title) } };
        lines.clear();
    };
    for (const QString &line : text.split(u'\n')) {
        const QString content = line.trimmed();
        const bool point = content.startsWith("- "_L1) || content.startsWith("* "_L1);
        if (line.startsWith("## "_L1)) {
            close();
            title = line.mid(3).trimmed();
        } else if (title.isEmpty() || content.isEmpty()) {
            continue;
        } else if (!point && line.startsWith(u' ') && !lines.isEmpty()) {
            // The end of a point that was cut in two lines.
            QVariantMap last = lines.takeLast().toMap();
            last[u"text"_s] = last[u"text"_s].toString() + u' ' + content;
            lines << last;
        } else {
            lines << QVariantMap { { u"text"_s, point ? content.mid(2).trimmed() : content }, { u"point"_s, point } };
        }
    }
    close();
    return parts;
}
