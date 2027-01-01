#include "../src/crash.h"

#include <QtTest>

using namespace Qt::StringLiterals;

// Moc gets lost in raw strings with \" inside: ' stands for ".
static QString quoted(const char *text)
{
    return QString::fromUtf8(text).replace(u'\'', u'"');
}

class TestCrash : public QObject {
    Q_OBJECT

    static QStringList keys(const QVariantList &list)
    {
        QStringList keys;
        for (const QVariant &one : list)
            keys << (one.toMap()[u"key"_s].toString() + u' ' + one.toMap()[u"subject"_s].toString()).trimmed();
        return keys;
    }

private slots:
    void log()
    {
        // The lines of github.com/ValveSoftware/Proton/issues/7639.
        QCOMPARE(keys(Crash::readLog(quoted(R"(Proton: 1700000000 proton-9.0-1
0110:err:module:import_dll Library MFC80.DLL (which is needed by L'D:\\steamapps\\common\\C-RUSH\\C-RUSH.exe') not found
0110:err:module:loader_init Importing dlls for L'D:\\steamapps\\common\\C-RUSH\\C-RUSH.exe' failed, status c0000135)"))), QStringList { u"file MFC80.DLL"_s });
        // A file missed by something that started all the same is not a cause.
        QCOMPARE(Crash::readLog(u"0024:err:module:import_dll Library foo.dll (which is needed by L\"C:\\\\bar.dll\") not found\n"_s).size(), 0);
        QCOMPARE(keys(Crash::readLog(u"err:   DxvkMemoryAllocator: Memory allocation failed\nerr:   DxvkSubmissionQueue: Command submission failed: VK_ERROR_DEVICE_LOST\n"_s)), (QStringList { u"video"_s, u"gpu"_s }));
        QCOMPARE(keys(Crash::readLog(u"wine: Unhandled page fault on read access to 0000000000000000 at address 0000000140001234 (thread 0024), starting debugger...\n"_s)), QStringList { u"itself"_s });
        QCOMPARE(Crash::readLog({}).size(), 0);
    }

    void journal()
    {
        const QVariantList list = Crash::readJournal(quoted(R"({'MESSAGE':'sending SIGTERM to process 4242 uid 1000 \'Cyberpunk2077.e\': oom_score 900, oom_score_adj 0, VmRSS 14000 MiB, cmdline \'x\'','__REALTIME_TIMESTAMP':'1700000000000000'}
{'MESSAGE':'Out of memory: Killed process 77 (firefox) total-vm:1kB','__REALTIME_TIMESTAMP':'1600000000000000'}
{'MESSAGE':'amdgpu 0000:03:00.0: amdgpu: ring gfx_0.0.0 timeout, signaled seq=1, emitted seq=3','__REALTIME_TIMESTAMP':'1700000001000000'}
{'MESSAGE':[1,2],'__REALTIME_TIMESTAMP':'1'}
not json
)").toUtf8());
        QCOMPARE(keys(list), (QStringList { u"memory Cyberpunk2077.e"_s, u"gpu"_s }));
        QCOMPARE(list[0].toMap()[u"when"_s].toDouble(), 1700000000000.0);
        QCOMPARE(keys(Crash::readJournal(quoted(R"({'MESSAGE':'NVRM: Xid (PCI:0000:01:00): 109, pid=123, name=Game.exe, Ch 00000001, errorString CTX SWITCH TIMEOUT','__REALTIME_TIMESTAMP':'5000'})").toUtf8())), QStringList { u"gpu"_s });
    }

    void dumps()
    {
        const QByteArray json = quoted(R"([{'time':1700000000000000,'pid':1,'uid':1000,'sig':11,'corefile':'none','exe':'/games/common/Hades/hades','size':null},{'time':1700000009000000,'exe':'/usr/bin/discord'}])").toUtf8();
        QCOMPARE(Crash::readDumps(json, u"/games/common/Hades"_s).size(), 1);
        QCOMPARE(Crash::readDumps(json, u"/games/common/Had"_s).size(), 0);
        QCOMPARE(Crash::readDumps(json, {}).size(), 0);
    }

    void options()
    {
        const QString file = quoted(R"('UserLocalConfigStore' { 'friends' { '730' { 'name' 'x' } } 'Software' { 'Valve' { 'Steam' { 'apps' {
            '730' { 'LastPlayed' '5' 'cloud' { 'LaunchOptions' 'no' } 'LaunchOptions' 'WINEDLLOVERRIDES=\'a,b=n\' gamemoderun %command% -novid' }
            '10' { 'LastPlayed' '6' } } } } } })");
        QCOMPARE(Crash::launchOptions(file, u"730"_s), u"WINEDLLOVERRIDES=\"a,b=n\" gamemoderun %command% -novid"_s);
        QCOMPARE(Crash::launchOptions(file, u"10"_s), QString());
        QCOMPARE(Crash::launchOptions(u"\"730\" {"_s, u"730"_s), QString());

        const auto nothing = [](const QString &) { return false; };
        QCOMPARE(Crash::missing(u"A=1 gamemoderun mangohud %command%"_s, nothing), (QStringList { u"gamemoderun"_s, u"mangohud"_s }));
        QCOMPARE(Crash::missing(u"gamescope -W 1920 -f -- mangohud %command%"_s, nothing), (QStringList { u"gamescope"_s, u"mangohud"_s }));
        QCOMPARE(Crash::missing(u"gamescope -f --force-grab-cursor foo %command%"_s, [](const QString &name) { return name == "gamescope"_L1; }), QStringList());
        QCOMPARE(Crash::missing(u"-novid -high"_s, nothing), QStringList());
    }

    void excerpt()
    {
        const QString text = Crash::excerpt(u"Proton: 10\n12.5:0100:0104:err:seh:x same\n13.5:0100:0104:err:seh:x same\n14:0100:0104:trace:loaddll:x\n"_s);
        QCOMPARE(text, u"Proton: 10\nerr:seh:x same"_s);
    }
};

QTEST_GUILESS_MAIN(TestCrash)
#include "crash.moc"
