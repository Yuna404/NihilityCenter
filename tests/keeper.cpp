#include "../src/keeper.h"

#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include <fcntl.h>
#include <sys/stat.h>

using namespace Qt::StringLiterals;

// The place of a file, in days, hours...
constexpr qint64 hour = 3600;
constexpr qint64 day = 24 * hour;

class TestKeeper : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<KeptFiles> m_kept;
    qint64 m_now = 0;
    KeptFiles::Limits m_limits;

    QString at(const QString &path) const { return m_home->filePath(path); }
    void write(const QString &path, const QByteArray &text)
    {
        QDir().mkpath(QFileInfo(at(path)).path());
        QFile file(at(path));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
        file.close();
        // Two writes of a test can happen in the same tick of the clock.
        static long tick = 0;
        const timespec times[2] { { m_now, ++tick }, { m_now, tick } };
        ::utimensat(AT_FDCWD, QFile::encodeName(at(path)).constData(), times, 0);
    }
    QByteArray read(const QString &path) const
    {
        QFile file(at(path));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : "?";
    }
    KeptFiles::Pass pass(qint64 later = hour)
    {
        m_now += later;
        return m_kept->pass({ at(u"Documents"_s) }, m_now, m_limits);
    }

private slots:
    void initTestCase()
    {
        if (!qEnvironmentVariableIsSet("KEEP_FILES_TEST"))
            QSKIP("KEEP_FILES_TEST is not set");
    }
    void init()
    {
        m_home = std::make_unique<QTemporaryDir>(qEnvironmentVariable("KEEP_FILES_TEST") + u"/home-XXXXXX"_s);
        QVERIFY(m_home->isValid());
        m_kept = std::make_unique<KeptFiles>(m_home->path().toStdString(), at(u".local/kept"_s).toStdString());
        m_now = 1'800'000'000 / day * day + 12 * hour;
        m_limits = { 1'000'000, 1'000'000'000, 0, 30 };
        QVERIFY(m_kept->possible());
    }

    void changedThenBack()
    {
        write(u"Documents/novel é.txt"_s, "one");
        QCOMPARE(pass().kept, 1);
        QCOMPARE(pass().kept, 0);
        write(u"Documents/novel é.txt"_s, "two");
        QCOMPARE(pass().kept, 1);
        const std::string path = "Documents/novel é.txt";
        KeptFiles::File file = m_kept->file(path);
        QCOMPARE(file.versions.size(), 2u);

        // Changed again since the last pass: this one is kept before it is replaced.
        write(u"Documents/novel é.txt"_s, "three");
        QCOMPARE(m_kept->restore(path, file.versions.back().id, m_now + 60), QString());
        QCOMPARE(read(u"Documents/novel é.txt"_s), "one");
        file = m_kept->file(path);
        QCOMPARE(file.versions.size(), 4u);
        QCOMPARE(file.versions[1].size, 5);
    }
    void deletedFolder()
    {
        write(u"Documents/trip/a/one.txt"_s, "1");
        write(u"Documents/trip/two.txt"_s, "22");
        pass();
        QVERIFY(QDir(at(u"Documents/trip"_s)).removeRecursively());
        pass();
        QVERIFY(m_kept->file("Documents/trip/two.txt").gone > 0);
        QCOMPARE(m_kept->missingFolder("Documents/trip/a/one.txt"), std::string("Documents/trip"));
        for (const auto &file : m_kept->files())
            QCOMPARE(m_kept->restore(file.path, file.versions.front().id, m_now), QString());
        QCOMPARE(read(u"Documents/trip/a/one.txt"_s), "1");
        QCOMPARE(m_kept->file("Documents/trip/two.txt").gone, 0);
        QCOMPARE(pass().kept, 0);
    }
    void wholeDocumentsGone()
    {
        write(u"Documents/one.txt"_s, "1");
        pass();
        QVERIFY(QDir(at(u"Documents"_s)).removeRecursively());
        pass();
        QCOMPARE(m_kept->restore("Documents/one.txt", m_kept->file("Documents/one.txt").versions.front().id, m_now), QString());
        QCOMPARE(read(u"Documents/one.txt"_s), "1");
    }
    void backAfterLong()
    {
        write(u"Documents/one.txt"_s, "1");
        pass();
        QVERIFY(QFile::rename(at(u"Documents/one.txt"_s), at(u"away.txt"_s)));
        pass();
        QVERIFY(QFile::rename(at(u"away.txt"_s), at(u"Documents/one.txt"_s)));
        pass(40 * day);
        QCOMPARE(m_kept->file("Documents/one.txt").gone, 0);
        QCOMPARE(m_kept->file("Documents/one.txt").versions.size(), 1u);
    }
    void movedIsNotDeleted()
    {
        write(u"Documents/one.txt"_s, "1");
        pass();
        write(u"Documents/one.txt"_s, "12");
        pass();
        QDir().mkpath(at(u"Documents/new"_s));
        QVERIFY(QFile::rename(at(u"Documents/one.txt"_s), at(u"Documents/new/two.txt"_s)));
        QCOMPARE(pass().kept, 0);
        QCOMPARE(m_kept->files().size(), 1u);
        QCOMPARE(m_kept->file("Documents/new/two.txt").versions.size(), 2u);
    }
    void fileThenFolder()
    {
        write(u"Documents/thing"_s, "file");
        pass();
        QFile::remove(at(u"Documents/thing"_s));
        write(u"Documents/thing/1700000000"_s, "inside");
        pass();
        QCOMPARE(m_kept->files().size(), 2u);
        QVERIFY(m_kept->file("Documents/thing").gone > 0);
        // A folder took its name: nothing is written over it.
        QCOMPARE(m_kept->restore("Documents/thing", m_kept->file("Documents/thing").versions.front().id, m_now), u"taken"_s);
        QCOMPARE(read(u"Documents/thing/1700000000"_s), "inside");
    }
    void leftOut()
    {
        write(u"Documents/.hidden"_s, "1");
        write(u"Documents/app/node_modules/x.js"_s, "1");
        write(u"Documents/film.mkv.part"_s, "1");
        write(u"Documents/big.iso"_s, QByteArray(1'000'001, 'x'));
        write(u"Videos/one.mp4"_s, "1");
        QFile::link(u"/etc/passwd"_s, at(u"Documents/link"_s));
        QCOMPARE(pass().kept, 0);
    }
    void cleaned()
    {
        write(u"Documents/one.txt"_s, "0");
        pass();
        for (int i = 1; i < 6; ++i) {
            write(u"Documents/one.txt"_s, QByteArray(i + 1, 'x'));
            pass();
        }
        QCOMPARE(m_kept->file("Documents/one.txt").versions.size(), 6u);
        pass(3 * day); // one for that day, and the real one
        QCOMPARE(m_kept->file("Documents/one.txt").versions.size(), 2u);
        QCOMPARE(m_kept->file("Documents/one.txt").versions.back().size, 5);
        pass(40 * day);
        QCOMPARE(m_kept->file("Documents/one.txt").versions.size(), 1u);
        QFile::remove(at(u"Documents/one.txt"_s));
        pass(hour);
        pass(29 * day);
        QCOMPARE(m_kept->files().size(), 1u);
        pass(2 * day);
        QVERIFY(m_kept->files().empty());
        QVERIFY(!QFile::exists(at(u".local/kept/v/Documents"_s)));
    }
    void notTooMuch()
    {
        m_limits.old = 1500;
        for (const QString &name : { u"a"_s, u"b"_s }) {
            write(u"Documents/"_s + name, QByteArray(1000, 'x'));
            pass();
            write(u"Documents/"_s + name, "small");
            pass();
        }
        QCOMPARE(m_kept->file("Documents/a").versions.size(), 1u); // the oldest leaves first
        QCOMPARE(m_kept->file("Documents/b").versions.size(), 2u);
        m_limits.free = 1e15;
        write(u"Documents/c"_s, "1");
        QVERIFY(pass().full);
        QVERIFY(m_kept->file("Documents/c").versions.empty());
    }
    void forgotten()
    {
        write(u"Documents/one/a"_s, "1");
        write(u"Documents/two"_s, "1");
        pass();
        QVERIFY(!m_kept->forget("../x") && !m_kept->forget("") && !m_kept->forget("/etc"));
        QVERIFY(m_kept->forget("Documents/one"));
        QCOMPARE(m_kept->files().size(), 1u);
        QVERIFY(m_kept->forgetAll());
        QCOMPARE(read(u"Documents/one/a"_s), "1");
    }
};

QTEST_GUILESS_MAIN(TestKeeper)
#include "keeper.moc"
