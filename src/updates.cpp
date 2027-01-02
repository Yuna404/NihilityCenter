#include "updates.h"

#include "configtext.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>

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

// ---- In Advance ---- //

// A service of NihilityOS follows this file.
static QString choice()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/nihilityos/updates"_s;
}

bool Updates::canPrepare() const
{
    return m_available && QFile::exists(qEnvironmentVariable("NIHILITY_CENTER_PREPARE", u"/etc/systemd/user/prepare-update.service"_s));
}

bool Updates::prepare() const
{
    return ConfigText::readText(choice()).trimmed() == "advance"_L1;
}

void Updates::setPrepare(bool on)
{
    const QString file = choice();
    if (!on)
        QFile::remove(file);
    else if (QDir().mkpath(QFileInfo(file).path()))
        ConfigText::writeText(file, u"advance\n"_s);
    emit prepareChanged();
}

// ---- Newest Version ---- //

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
                             "text = file: if builtins.pathExists (source.outPath + file) then builtins.readFile (source.outPath + file) else \"\"; in { id = source.rev or source.narHash; date = source.lastModified or 0; "
                             "french = text \"/CHANGELOG.md\"; english = text \"/CHANGELOG.en.md\"; }; "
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
        m_version = next["id"_L1].toString();
        m_installed = now["date"_L1].toInteger();
        m_newest = next["date"_L1].toInteger();
        m_newestTexts = { next["french"_L1].toString(), next["english"_L1].toString() };
        m_installedTexts = { now["french"_L1].toString(), now["english"_L1].toString() };
    }
    translate();
}

void Updates::translate()
{
    if (m_state == "idle"_L1)
        return;
    m_changelog = read(m_newestTexts, m_installedTexts, QLocale().language() == QLocale::French);
    emit changed();
}

namespace {

struct Version {
    QString name; // the title in French: the same in both files
    QString title;
    QVariantList lines;
};

// "## " starts a version, "- " a point. The rest is plain text. In the English file, "### " gives the English title.
QList<Version> versions(const QString &text, bool translated)
{
    QList<Version> list;
    for (const QString &line : text.split(u'\n')) {
        // The marks around a name of file would show as they are.
        const QString content = line.trimmed().remove(u'`');
        const bool point = content.startsWith("- "_L1) || content.startsWith("* "_L1);
        if (line.startsWith("## "_L1)) {
            const QString title = line.mid(3).trimmed();
            list << Version { title, title, {} };
        } else if (list.isEmpty() || content.isEmpty()) {
            continue;
        } else if (translated && line.startsWith("### "_L1) && list.last().lines.isEmpty()) {
            list.last().title = line.mid(4).trimmed();
        } else if (QVariantList &lines = list.last().lines; !point && line.startsWith(u' ') && !lines.isEmpty()) {
            // The end of a point that was cut in two lines.
            QVariantMap last = lines.takeLast().toMap();
            last[u"text"_s] = last[u"text"_s].toString() + u' ' + content;
            lines << last;
        } else {
            lines << QVariantMap { { u"text"_s, point ? content.mid(2).trimmed() : content }, { u"point"_s, point } };
        }
    }
    return list;
}

qsizetype find(const QList<Version> &list, const QString &name)
{
    for (qsizetype i = 0; i < list.size(); ++i)
        if (list[i].name == name)
            return i;
    return -1;
}

} // namespace

// A version that is missing in one language is shown in the other.
QVariantList Updates::read(const Texts &newest, const Texts &installed, bool french)
{
    QList<Version> list = versions(newest.french, false);
    const QList<Version> english = versions(newest.english, true);
    // From the oldest: one that only exists in English goes just above the one that follows it.
    qsizetype place = list.size();
    for (auto it = english.crbegin(); it != english.crend(); ++it) {
        if (const qsizetype known = find(list, it->name); known < 0) {
            list.insert(place, *it);
        } else {
            place = known;
            if (!french && !it->lines.isEmpty())
                list[known] = *it;
        }
    }

    const QList<Version> here = versions(installed.french, false) + versions(installed.english, true);
    QVariantList parts;
    for (const Version &version : std::as_const(list))
        parts << QVariantMap { { u"title"_s, version.title }, { u"lines"_s, version.lines }, { u"fresh"_s, find(here, version.name) < 0 } };
    return parts;
}
