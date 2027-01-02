#include "pointers.h"

#include "desktop.h"

#include <QBuffer>
#include <QFutureWatcher>
#include <QImageReader>
#include <QPainter>
#include <QTemporaryDir>
#include <QUrl>
#include <QtConcurrentRun>
#include <QtEndian>

#include <zlib.h>

using namespace Qt::StringLiterals;

namespace {

constexpr qint64 largest = 16 << 20; // of one file
constexpr qint64 together = 128 << 20;
constexpr int most = 2000; // files
const auto ours = "Comment=Made by Nihility Customisation\n"_ba;

// What each pointer of Windows is for Linux, the real name first. The long ones are what some old programs ask for.
// Same choices as win2xcur (GPL 3).
struct Role {
    const char *id;
    const char *windows; // in the names of the files
    const char *names;
};
// In the order of the schemes of Windows.
const Role all[] {
    { "arrow", "normal|arrow|pointer|default|正常", "default arrow left_ptr top_left_arrow left-arrow right-arrow down-arrow sb_left_arrow sb_right_arrow sb_down_arrow grab openhand alias link dnd-link 3085a0e285430894940527032f8b26df 640fb0e74195791501fd1ed57b41487f a2a266d0498c3104214a47bd64ab0fc8 top_left_corner top_right_corner bottom_left_corner bottom_right_corner top_side bottom_side left_side right_side ul_angle ur_angle ll_angle lr_angle right_ptr draft_large draft_small vertical-text copy dnd-copy 1081e37283d90000800003c07f3ef6bf 6407b0e94181790501fd1e167b474872 b66166c04f8c3109214a4fbd64a50fc8 zoom-in zoom-out dotbox dot_box_mask draped_box icon target context-menu center_ptr color-picker X_cursor x-cursor pirate" },
    { "help", "help|帮助", "help left_ptr_help question_arrow whats_this 5c6cd98b3f3ebcb1f9c7f1c204630408 d9ce0ab605698f320427677b458ad60b" },
    { "working", "work|background|appstart|progress|后台", "progress half-busy left_ptr_watch 00000000000000020006000e7e9ffc3f 08e8e1c95fe2fc01f976f1e063a24ccd 3ecb610c1bf2410f44200f48c40d3599" },
    { "wait", "busy|wait|load|忙", "wait watch" },
    { "cross", "precis|cross|精确", "crosshair cross tcross cross_reverse diamond_cross cell plus" },
    { "text", "text|beam|文本", "text ibeam xterm" },
    { "pen", "hand ?writ|pen|handwriting|手写", "pencil draft" },
    { "no", "unavail|not ?allow|forbid|^no$|不可用", "not-allowed circle crossed_circle 03b6e0fcb3499374a867c041f52298f0 forbidden no-drop dnd-no-drop" },
    { "ns", "vert|sizens|^ns$|垂直", "ns-resize size_ver size-ver n-resize s-resize v_double_arrow sb_v_double_arrow row-resize split_v double_arrow 00008160000006810000408080010102 2870a09082c103050810ffdffffe0204" },
    { "ew", "horz|horiz|sizewe|^ew$|水平", "ew-resize size_hor size-hor e-resize w-resize h_double_arrow sb_h_double_arrow col-resize split_h 14fef782d02440884392942c11205230 028006030e0e7ebffc7f7070c0600140" },
    { "nwse", "dia\\w* ?\\w* ?1|dgn1|nwse|沿对角线调整大小1", "nwse-resize size_fdiag size-fdiag nw-resize se-resize bd_double_arrow c7088f0f3e6c8088236ef8e1e3e70000" },
    { "nesw", "dia\\w* ?\\w* ?2|dgn2|nesw|沿对角线调整大小2", "nesw-resize size_bdiag size-bdiag ne-resize sw-resize fd_double_arrow fcf1c3c7cd4491d801f1e1c78f100000" },
    { "move", "move|sizeall|移动", "move fleur size_all all-scroll grabbing closedhand dnd-move dnd-none dnd-ask 4498f0e0c1937ffe01fd06f973665830 9081237383d90e509aa00f00170e968f fcf21c00b30f7e3f83fe0dfd12e71cff" },
    { "up", "alter|^up$|up ?arrow|候选", "up-arrow sb_up_arrow" },
    { "hand", "link|hand|链接", "pointer pointing_hand hand hand1 hand2 9d800788f1b08800ae810202380a0822 e29285e634086352946a0e7090d73106" },
};

quint32 number(const QByteArray &data, qsizetype place)
{
    return place >= 0 && place + 4 <= data.size() ? qFromLittleEndian<quint32>(data.constData() + place) : 0;
}

quint32 half(const QByteArray &data, qsizetype place)
{
    return place >= 0 && place + 2 <= data.size() ? qFromLittleEndian<quint16>(data.constData() + place) : 0;
}

bool wanted(const QString &path)
{
    return path.endsWith(".ani"_L1, Qt::CaseInsensitive) || path.endsWith(".cur"_L1, Qt::CaseInsensitive) || path.endsWith(".inf"_L1, Qt::CaseInsensitive);
}

QString words(const QByteArray &data)
{
    if (data.startsWith("\xff\xfe"))
        return QStringDecoder(QStringDecoder::Utf16LE).decode(data);
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString text = decoder.decode(data);
    return decoder.hasError() ? QString::fromLatin1(data) : text;
}

struct Picture {
    QImage image;
    QPoint spot; // the point that clicks
};

// The pictures of a .cur, one for each size.
QList<Picture> still(const QByteArray &data)
{
    QList<Picture> list;
    if (number(data, 0) != 0x00020000 && number(data, 0) != 0x00010000) // some .ani hold icons
        return list;
    const int count = std::min(half(data, 4), 32u);
    for (int i = 0; i < count; ++i) {
        // One by one, so a damaged picture does not take the others with it.
        const QByteArray row = data.mid(6 + 16 * i, 16);
        const QByteArray body = data.mid(number(row, 12), number(row, 8));
        if (row.size() < 16 || body.isEmpty())
            continue;
        QByteArray alone = data.left(4) + QByteArray("\1\0", 2) + row.left(12) + QByteArray("\x16\0\0\0", 4) + body;
        QBuffer buffer(&alone);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer, "ico");
        if (const QSize size = reader.size(); size.width() > 512 || size.height() > 512)
            continue;
        const QImage image = reader.read().convertToFormat(QImage::Format_ARGB32);
        if (image.isNull())
            continue;
        const bool pointer = data[2] == 2;
        list << Picture { image, QPoint(std::min<int>(pointer ? half(row, 4) : 0, image.width() - 1), std::min<int>(pointer ? half(row, 6) : 0, image.height() - 1)) };
    }
    return list;
}

struct Step {
    QList<Picture> pictures;
    int delay = 0; // in milliseconds
};

QList<Step> steps(const QByteArray &data)
{
    if (!data.startsWith("RIFF") || data.mid(8, 4) != "ACON")
        return { { still(data), 0 } };
    QList<QList<Picture>> frames;
    QList<quint32> order;
    QList<quint32> rates;
    quint32 rate = 6;
    const auto numbers = [&data](qsizetype from, qsizetype size) {
        QList<quint32> list;
        for (qsizetype i = 0; i + 4 <= size && list.size() < 120; i += 4)
            list << number(data, from + i);
        return list;
    };
    for (qsizetype place = 12; place + 8 <= data.size();) {
        const QByteArray name = data.mid(place, 4);
        const qint64 size = number(data, place + 4);
        place += 8;
        if (name == "LIST" && data.mid(place, 4) == "fram") { // its pictures come next
            place += 4;
            continue;
        }
        if (name == "anih")
            rate = number(data, place + 28);
        else if (name == "rate")
            rates = numbers(place, size);
        else if (name == "seq ")
            order = numbers(place, size);
        else if (name == "icon" && frames.size() < 120)
            frames << still(data.mid(place, size));
        place += size + (size & 1);
    }
    if (order.isEmpty())
        for (qsizetype i = 0; i < frames.size(); ++i)
            order << quint32(i);
    QList<Step> list;
    for (qsizetype i = 0; i < order.size(); ++i)
        if (order[i] < frames.size() && !frames[order[i]].isEmpty())
            list << Step { frames[order[i]], int(std::clamp<quint64>(quint64(rates.value(i, rate)) * 1000 / 60, 16, 60000)) };
    return list;
}

// A drawing made of visible squares stays sharp when it grows.
bool pixelArt(const QImage &image)
{
    int full = 0;
    int soft = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const int alpha = qAlpha(image.pixel(x, y));
            full += alpha > 250;
            soft += alpha > 5 && alpha <= 250;
        }
    return soft * 20 < full;
}

bool empty(const QImage &image)
{
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (qAlpha(image.pixel(x, y)) > 5)
                return false;
    return true;
}

Picture sized(const QList<Picture> &pictures, int side)
{
    // The nearest that is large enough, else the largest.
    const Picture *best = &pictures.first();
    for (const Picture &one : pictures) {
        const int now = best->image.width();
        const int next = one.image.width();
        if (now < side ? next > now : next >= side && next < now)
            best = &one;
    }
    QImage image = best->image;
    const double factor = double(side) / std::max(image.width(), image.height());
    if (factor == 1)
        return *best;
    const QSize size(std::max(1, qRound(image.width() * factor)), std::max(1, qRound(image.height() * factor)));
    if (factor > 1 && pixelArt(image))
        image = image.scaled(image.size() * int(std::ceil(factor)), Qt::IgnoreAspectRatio, Qt::FastTransformation);
    return { image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), QPoint(int(best->spot.x() * factor), int(best->spot.y() * factor)) };
}

void put(QByteArray *data, quint32 value)
{
    const quint32 little = qToLittleEndian(value);
    data->append(reinterpret_cast<const char *>(&little), 4);
}

bool write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QString tidy(const QString &name)
{
    static const QRegularExpression odd(u"[^\\w.()+]+"_s, QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression ends(u"^[-_.]+|[-_.]+$"_s);
    return QString(name).replace(odd, u"-"_s).left(60).remove(ends);
}

} // namespace

// ---- Files ---- //

Pointers::Files Pointers::unzip(const QByteArray &zip, QString *problem)
{
    Files files;
    const qsizetype end = zip.lastIndexOf("PK\5\6");
    if (!zip.startsWith("PK") || end < 0) {
        *problem = u"archive"_s;
        return files;
    }
    const int count = int(half(zip, end + 10));
    qint64 total = 0;
    qsizetype row = number(zip, end + 16);
    for (int i = 0; i < count && zip.mid(row, 4) == "PK\1\2"; ++i) {
        const int method = int(half(zip, row + 10));
        const qint64 packed = number(zip, row + 20);
        const qint64 size = number(zip, row + 24);
        const QString name = words(zip.mid(row + 46, half(zip, row + 28)));
        const qsizetype local = number(zip, row + 42);
        const bool secret = half(zip, row + 8) & 1;
        row += 46 + half(zip, row + 28) + half(zip, row + 30) + half(zip, row + 32);
        // The names only serve to tell the files apart: nothing is written with them.
        if (!wanted(name) || name.contains("__MACOSX"_L1))
            continue;
        total += size;
        if (size > largest || total > together || files.size() >= most) {
            *problem = u"large"_s;
            return {};
        }
        const QByteArray body = zip.mid(local + 30 + half(zip, local + 26) + half(zip, local + 28), packed);
        if (secret || zip.mid(local, 4) != "PK\3\4" || body.size() != packed || (method != 0 && method != 8)) {
            *problem = u"archive"_s;
            return {};
        }
        QByteArray data = body;
        if (method == 8) {
            data = QByteArray(size, Qt::Uninitialized); // never more than what it announced
            z_stream stream {};
            stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(body.constData()));
            stream.avail_in = uInt(body.size());
            stream.next_out = reinterpret_cast<Bytef *>(data.data());
            stream.avail_out = uInt(data.size());
            const bool good = inflateInit2(&stream, -MAX_WBITS) == Z_OK && inflate(&stream, Z_FINISH) == Z_STREAM_END && qint64(stream.total_out) == size;
            inflateEnd(&stream);
            if (!good) {
                *problem = u"archive"_s;
                return {};
            }
        }
        files.insert(name, data);
    }
    return files;
}

Pointers::Files Pointers::read(const QString &path, QString *problem)
{
    const QFileInfo about(path);
    if (!about.isDir()) {
        QFile file(path);
        if (!about.isFile() || !file.open(QIODevice::ReadOnly)) {
            *problem = u"open"_s;
            return {};
        }
        if (file.size() > together) {
            *problem = u"large"_s;
            return {};
        }
        return unzip(file.readAll(), problem);
    }
    Files files;
    qint64 total = 0;
    int seen = 0;
    QDirIterator it(path, QDir::Files | QDir::NoSymLinks | QDir::Readable, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo one = it.nextFileInfo();
        if (++seen > 20000) { // a whole disk was chosen
            *problem = u"large"_s;
            return {};
        }
        if (!wanted(one.fileName()) || one.size() > largest)
            continue;
        total += one.size();
        if (total > together || files.size() >= most) {
            *problem = u"large"_s;
            return {};
        }
        QFile file(one.filePath());
        if (file.open(QIODevice::ReadOnly))
            files.insert(one.filePath().mid(path.size()), file.readAll());
    }
    return files;
}

QMap<QString, QString> Pointers::roles(const QStringList &files, const QString &inf, QString *name)
{
    QMap<QString, QString> here; // without the capitals, like Windows
    for (const QString &file : files)
        if (!file.endsWith(".inf"_L1, Qt::CaseInsensitive))
            here.insert(file.section(u'/', -1).toLower(), file);

    // [Strings]: pointer = "Normal.ani"
    QMap<QString, QString> strings;
    static const QRegularExpression line(u"^\\s*([\\w.-]+)\\s*=\\s*\"?([^\"\\r\\n]*?)\"?\\s*$"_s, QRegularExpression::MultilineOption);
    for (const QRegularExpressionMatch &match : line.globalMatch(inf))
        strings.insert(match.captured(1).toLower(), match.captured(2));
    const auto open = [&strings](QString text) {
        static const QRegularExpression word(u"%([\\w.-]+)%"_s);
        QString out;
        qsizetype from = 0;
        for (const QRegularExpressionMatch &match : word.globalMatch(text)) {
            out += QStringView(text).mid(from, match.capturedStart() - from) + strings.value(match.captured(1).toLower());
            from = match.capturedEnd();
        }
        return out + text.mid(from);
    };
    const auto last = [](const QString &path) { return path.trimmed().section(u'\\', -1).section(u'/', -1).toLower(); };

    QMap<QString, QString> found;
    // HKCU,"Control Panel\Cursors\Schemes","name",,"arrow,help,..."
    static const QRegularExpression scheme(u"Control Panel\\\\Cursors\\\\Schemes\"?\\s*,\\s*\"?([^\",]*)\"?\\s*,[^,]*,\\s*\"?([^\"\\r\\n]*)"_s, QRegularExpression::CaseInsensitiveOption);
    if (const QRegularExpressionMatch match = scheme.match(inf); match.hasMatch()) {
        *name = open(match.captured(1)).trimmed();
        const QStringList list = open(match.captured(2)).split(u',');
        for (qsizetype i = 0; i < std::min<qsizetype>(list.size(), std::size(all)); ++i)
            if (const QString file = here.value(last(list[i])); !file.isEmpty())
                found.insert(QLatin1StringView(all[i].id), file);
    }
    // What is left, by the names of the files. The last words are the widest: "Handwriting" is not the hand of the links.
    QStringList rest = here.keys();
    rest.removeIf([&](const QString &file) { return found.values().contains(here[file]); });
    for (const Role &role : all) {
        if (found.contains(QLatin1StringView(role.id)))
            continue;
        const QRegularExpression shape(QString::fromUtf8(role.windows), QRegularExpression::CaseInsensitiveOption);
        for (const QString &file : std::as_const(rest)) {
            static const QRegularExpression glue(u"aero|[_-]+"_s);
            if (shape.match(file.chopped(4).replace(glue, u" "_s).simplified()).hasMatch()) {
                found.insert(QLatin1StringView(role.id), here[file]);
                rest.removeAll(QString(file));
                break;
            }
        }
    }
    return found;
}

// ---- Conversion ---- //

QByteArray Pointers::convert(const QByteArray &cursor)
{
    QList<Step> list = steps(cursor);
    list.removeIf([](const Step &step) { return step.pictures.isEmpty(); });
    // Some old ones only turn over the colors under them. Nothing would be seen here.
    if (list.isEmpty() || std::ranges::all_of(list, [](const Step &step) { return empty(step.pictures.first().image); }))
        return {};
    constexpr quint32 kind = 0xfffd0002;
    const QList<int> sides { 24, 32, 48, 64, 96 };
    const quint32 count = quint32(list.size() * sides.size());
    QByteArray table("Xcur", 4);
    put(&table, 16);
    put(&table, 0x10000);
    put(&table, count);
    QByteArray body;
    for (const int side : sides)
        for (const Step &step : std::as_const(list)) {
            const Picture one = sized(step.pictures, side);
            const QImage image = one.image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            put(&table, kind);
            put(&table, quint32(side));
            put(&table, 16 + 12 * count + quint32(body.size()));
            for (const quint32 value : { 36u, kind, quint32(side), 1u, quint32(image.width()), quint32(image.height()), quint32(one.spot.x()), quint32(one.spot.y()), quint32(step.delay) })
                put(&body, value);
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    put(&body, reinterpret_cast<const quint32 *>(image.constScanLine(y))[x]);
        }
    return table + body;
}

QStringList Pointers::install(const QString &path, const QString &icons, QString *problem)
{
    const Files files = read(path, problem);
    if (!problem->isEmpty())
        return {};
    // Each folder with an arrow is a theme: some archives hold one for each color.
    QMap<QString, QStringList> folders;
    for (auto it = files.cbegin(); it != files.cend(); ++it)
        folders[it.key().section(u'/', 0, -2)] << it.key();

    QStringList added;
    for (auto it = folders.cbegin(); it != folders.cend() && added.size() < 20; ++it) {
        QString inf;
        for (const QString &file : *it)
            if (file.endsWith(".inf"_L1, Qt::CaseInsensitive) && !inf.contains("Schemes"_L1))
                inf = words(files[file]);
        QString name;
        const QMap<QString, QString> found = roles(*it, inf, &name);
        const QByteArray arrow = convert(files.value(found.value(u"arrow"_s)));
        if (arrow.isEmpty())
            continue;
        const QString folder = it.key().section(u'/', -1);
        static const QRegularExpression vague(u"^(cursors?|ani|cur|windows|files?|)$"_s, QRegularExpression::CaseInsensitiveOption);
        name = tidy(name);
        if (name.isEmpty())
            name = tidy(vague.match(folder).hasMatch() ? QFileInfo(path).isDir() ? QFileInfo(path).fileName() : QFileInfo(path).completeBaseName() : folder);
        if (name.isEmpty() || name.compare("default"_L1, Qt::CaseInsensitive) == 0)
            name = u"Windows"_s;
        // The same one again takes its place. A theme that is not ours is never touched.
        const QString first = name;
        const auto taken = [&] {
            QFile index(icons + u'/' + name + u"/index.theme"_s);
            return added.contains(name) || (QFileInfo::exists(icons + u'/' + name) && !(index.open(QIODevice::ReadOnly) && index.read(4096).contains(ours)));
        };
        for (int i = 2; taken(); ++i)
            name = first + u'-' + QString::number(i);

        QDir().mkpath(icons);
        QTemporaryDir work(icons + u"/.nihility-new-XXXXXX"_s);
        const QString cursors = work.filePath(u"new/cursors"_s);
        bool good = work.isValid() && QDir().mkpath(cursors)
            && write(work.filePath(u"new/index.theme"_s), "[Icon Theme]\nName=" + name.toUtf8() + '\n' + ours + "Inherits=Adwaita\n");
        for (const Role &role : all) {
            const QString file = found.value(QLatin1StringView(role.id));
            const QByteArray data = role.id == "arrow"_L1 ? arrow : convert(files.value(file));
            if (data.isEmpty()) // the one of Adwaita
                continue;
            const QStringList names = QString::fromLatin1(role.names).split(u' ');
            good = good && write(cursors + u'/' + names.first(), data);
            for (const QString &other : names.mid(1))
                good = good && QFile::link(names.first(), cursors + u'/' + other);
        }
        if (!good || !removeFolder(icons + u'/' + name) || !QDir().rename(work.filePath(u"new"_s), icons + u'/' + name)) {
            *problem = u"write"_s;
            return added;
        }
        added << name;
    }
    if (added.isEmpty())
        *problem = u"none"_s;
    return added;
}

// ---- Window ---- //

void Pointers::add(const QString &address)
{
    if (m_busy)
        return;
    const QUrl url(address);
    const QString path = QDir::cleanPath(url.isLocalFile() ? url.toLocalFile() : address);
    m_busy = true;
    m_problem.clear();
    m_added.clear();
    emit changed();
    using Answer = std::pair<QStringList, QString>;
    auto *watcher = new QFutureWatcher<Answer>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        m_busy = false;
        std::tie(m_added, m_problem) = watcher->result();
        emit changed();
        if (!m_added.isEmpty())
            emit finished(m_added);
    });
    watcher->setFuture(QtConcurrent::run([path] {
        QString problem;
        const QStringList themes = install(path, QDir::homePath() + u"/.icons"_s, &problem);
        return Answer { themes, problem };
    }));
}

void Pointers::acknowledge()
{
    m_added.clear();
    m_problem.clear();
    emit changed();
}
