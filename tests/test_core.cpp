#include "MockHttp.h"
#include "core/Installer.h"
#include "core/Playit.h"
#include "core/ServerProcess.h"
#include <QJsonArray>
#include <QLockFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

static const QByteArray kJar = "PK fake jar";
static QString hashOf(QCryptographicHash::Algorithm a) { return QCryptographicHash::hash(kJar, a).toHex(); }

class CoreTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;
    MockHttp m_mock;

    void fakeJava(int major)
    {
        const QString dir = QString("%1/%2/bin").arg(Paths::java()).arg(major);
        QDir().mkpath(dir);
        QFile::copy(TEST_DIR "/fake_java.sh", dir + "/java");
    }
    ServerInfo makeServer(const QString &name)
    {
        ServerInfo s;
        s.name = name;
        s.version = "26.4.1";
        s.javaMajor = 25;
        s.ramMb = 2048;
        s.dir = ServerStore::uniqueDir(name);
        QDir().mkpath(s.dir);
        QTcpServer probe;
        probe.listen(QHostAddress::Any);
        Properties p;
        p.set("server-port", QString::number(probe.serverPort()));
        p.save(s.propertiesPath());
        s.save();
        return s;
    }

// Тела вынесены из класса: moc спотыкается о сырые строки с JSON внутри него.
private slots:
    void initTestCase();
    void propertiesKeepOrderCommentsAndUnknownKeys();
    void propertiesParseJavaFormat();
    void javaVersion();
    void gameRuleVersions();
    void serverDirsStayInsideAndUnique();
    void oldNameDataIsMigrated();
    void versionLists();
    void install_data();
    void install();
    void corruptedDownloadIsRejected();
    void serverLifecycle();
    void crashIsExplained();
    void busyPortIsReported();
    void playitLinkCreateMoveUnlink();
    void playitFallsBackToSite();
};

void CoreTest::initTestCase()
{
    const QString b = m_mock.base();
    qputenv("XDG_DATA_HOME", m_home.path().toUtf8());
    for (const char *e : {"LINUXCRAFT_MOJANG_BASE", "LINUXCRAFT_PAPER_BASE", "LINUXCRAFT_FABRIC_BASE",
                          "LINUXCRAFT_ADOPTIUM_BASE", "LINUXCRAFT_PLAYIT_API", "LINUXCRAFT_PLAYIT_SITE"})
        qputenv(e, b.toUtf8());
    qputenv("LINUXCRAFT_PLAYIT_AGENT", TEST_DIR "/fake_agent.sh");
    qputenv("no_proxy", "127.0.0.1");

    m_mock.json("/mc/game/version_manifest_v2.json", QString(R"({"versions":[
        {"id":"26.4.1","type":"release","url":"%1/v/26.4.1.json"},
        {"id":"26.4.1-rc-4","type":"snapshot","url":"%1/v/x.json"},
        {"id":"1.20.1","type":"release","url":"%1/v/1.20.1.json"},
        {"id":"1.7.10","type":"release","url":"%1/v/1.7.10.json"}]})").arg(b));
    m_mock.json("/v/26.4.1.json", QString(R"({"javaVersion":{"majorVersion":25},
        "downloads":{"server":{"url":"%1/server.jar","sha1":"%2"}}})").arg(b, hashOf(QCryptographicHash::Sha1)));
    m_mock.json("/v/1.20.1.json", QString(R"({"javaVersion":{"majorVersion":17},
        "downloads":{"server":{"url":"%1/server.jar","sha1":"%2"}}})").arg(b, QString(40, '0')));
    m_mock.json("/v3/projects/paper", R"({"versions":{"1.21":["1.21.11","1.21.9","1.21.11-rc1"],"26.4":["26.4.1"],"1.8":["1.8.8"]}})");
    m_mock.json("/v3/projects/paper/versions/26.4.1/builds", QString(R"([
        {"id":12,"channel":"ALPHA","downloads":{"server:default":{"url":"%1/bad.jar","checksums":{"sha256":"00"}}}},
        {"id":11,"channel":"STABLE","downloads":{"server:default":{"url":"%1/server.jar","checksums":{"sha256":"%2"}}}},
        {"id":10,"channel":"STABLE","downloads":{"server:default":{"url":"%1/bad.jar","checksums":{"sha256":"00"}}}}])")
        .arg(b, hashOf(QCryptographicHash::Sha256)));
    m_mock.json("/v2/versions/game", R"([{"version":"26.5-snapshot-1","stable":false},{"version":"26.4.1","stable":true}])");
    m_mock.json("/v2/versions/loader/26.4.1", R"([{"loader":{"version":"0.20.0","stable":true}},{"loader":{"version":"0.19.0","stable":false}}])");
    m_mock.json("/v2/versions/installer", R"([{"version":"2.0.1","stable":true},{"version":"2.0.0","stable":false}])");
    m_mock.routes["/server.jar"] = m_mock.routes["/v2/versions/loader/26.4.1/0.20.0/2.0.1/server/jar"]
        = [](auto &&...) { return kJar; };
    fakeJava(25);
    fakeJava(17);
}

void CoreTest::propertiesKeepOrderCommentsAndUnknownKeys()
{
    const QByteArray src = "#Minecraft server properties\n#Mon Dec 28\nmotd=A Server\nmy-mod.key=1\nlevel-seed=\n";
    Properties p = Properties::parse(src);
    QCOMPARE(p.serialize(), src);
    p.set("motd", QString::fromUtf8("Привет: §aмир = #1"));
    const QByteArray out = p.serialize();
    for (char c : out)
        QVERIFY(uchar(c) < 0x7f);
    QCOMPARE(Properties::parse(out).value("motd"), QString::fromUtf8("Привет: §aмир = #1"));
    QCOMPARE(Properties::parse(out).keys(), QStringList({"motd", "my-mod.key", "level-seed"}));
}

void CoreTest::propertiesParseJavaFormat()
{
    const Properties p = Properties::parse("a : b\r\nurl=https\\://x.y/\\u043f\nlong=one\\\n   two\nutf=Ёж\nend=\\u12\n");
    QCOMPARE(p.value("a"), "b");
    QCOMPARE(p.value("url"), QString::fromUtf8("https://x.y/п"));
    QCOMPARE(p.value("long"), "onetwo");
    QCOMPARE(p.value("utf"), QString::fromUtf8("Ёж"));
    QCOMPARE(p.value("end"), "u12");
}

void CoreTest::javaVersion()
{
    QCOMPARE(JavaRuntime::parseMajor("openjdk version \"21.0.1\" 2023-10-17"), 21);
    QCOMPARE(JavaRuntime::parseMajor("java version \"1.8.0_392\""), 8);
    QCOMPARE(JavaRuntime::parseMajor("Picked up X\nopenjdk version \"25\" 2025-09-16"), 25);
    QCOMPARE(JavaRuntime::parseMajor("garbage"), 0);
}

void CoreTest::gameRuleVersions()
{
    ServerInfo s;
    s.version = "1.21.8"; QVERIFY(!s.usesGameRules());
    s.version = "1.21.9"; QVERIFY(s.usesGameRules());
    s.version = "26.4.1"; QVERIFY(s.usesGameRules());
}

void CoreTest::serverDirsStayInsideAndUnique()
{
    const QString d = ServerStore::uniqueDir("../../etc/passwd");
    QCOMPARE(QFileInfo(d).absolutePath(), QFileInfo(Paths::servers()).absoluteFilePath());
    QDir().mkpath(ServerStore::uniqueDir(QString::fromUtf8("Мир")));
    QVERIFY(ServerStore::uniqueDir(QString::fromUtf8("Мир")).endsWith("/mir-2"));
    QVERIFY(ServerStore::uniqueDir(QString::fromUtf8("服务器")).endsWith("/server"));
}

void CoreTest::oldNameDataIsMigrated()
{
    QTemporaryDir home;
    const QByteArray before = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", home.path().toUtf8());
    const QString old = home.path() + "/cubedock/servers/mir";
    QDir().mkpath(old);
    QFile f(old + "/cubedock.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(R"({"name":"Mir","core":"paper","version":"26.4.1","java":25,"ramMb":2048})");
    f.close();
    QLockFile running(home.path() + "/cubedock/cubedock.lock");
    QVERIFY(running.lock());
    QVERIFY(!Paths::migrateOldData()); // старая версия открыта
    QVERIFY(QDir(old).exists());
    running.unlock();
    QVERIFY(Paths::migrateOldData());
    const auto servers = ServerStore::list();
    QCOMPARE(servers.size(), 1);
    QCOMPARE(servers[0].name, "Mir");
    QVERIFY(servers[0].dir.contains("/linuxcraft/servers/mir"));
    QVERIFY(!QDir(home.path() + "/cubedock").exists());
    qputenv("XDG_DATA_HOME", before);
}

void CoreTest::versionLists()
{
    VersionCatalog c;
    QHash<int, QStringList> got;
    for (Core core : {Core::Vanilla, Core::Paper, Core::Fabric})
        c.versions(core, [&got, core](const QStringList &v, const QString &e) { QVERIFY2(e.isEmpty(), qPrintable(e)); got[int(core)] = v; });
    QTRY_COMPARE(got.size(), 3);
    QCOMPARE(got[int(Core::Vanilla)], QStringList({"26.4.1", "1.20.1"}));
    QCOMPARE(got[int(Core::Paper)], QStringList({"26.4.1", "1.21.11", "1.21.9", "1.8.8"}));
    QCOMPARE(got[int(Core::Fabric)], QStringList({"26.4.1"}));
    QVERIFY(m_mock.lastUserAgent.contains("LinuxCraft/"));
}

void CoreTest::install_data()
{
    QTest::addColumn<int>("core");
    QTest::addColumn<QString>("build");
    QTest::newRow("vanilla") << int(Core::Vanilla) << "";
    QTest::newRow("paper") << int(Core::Paper) << "11";
    QTest::newRow("fabric") << int(Core::Fabric) << "0.20.0";
}

void CoreTest::install()
{
    QFETCH(int, core);
    QFETCH(QString, build);
    VersionCatalog c;
    Installer inst(&c);
    QSignalSpy bad(&inst, &Installer::failed);
    std::optional<ServerInfo> got;
    connect(&inst, &Installer::finished, this, [&](const ServerInfo &s) { got = s; });
    ServerInfo s;
    s.name = "Install " + coreId(Core(core));
    s.core = Core(core);
    s.version = "26.4.1";
    Properties p;
    p.set("motd", "hi");
    inst.create(s, p);
    QTRY_VERIFY2(got || !bad.isEmpty(), "timeout");
    QVERIFY2(got, bad.isEmpty() ? "" : qPrintable(bad[0][0].toString()));
    QCOMPARE(got->build, build);
    QCOMPARE(got->javaMajor, 25);
    QFile jar(got->jarPath());
    QVERIFY(jar.open(QIODevice::ReadOnly));
    QCOMPARE(jar.readAll(), kJar);
    QCOMPARE(Properties::load(got->propertiesPath()).value("motd"), "hi");
    QVERIFY(ServerInfo::load(got->dir).has_value());
}

void CoreTest::corruptedDownloadIsRejected()
{
    VersionCatalog c;
    Installer inst(&c);
    QSignalSpy bad(&inst, &Installer::failed);
    ServerInfo s;
    s.name = "Broken";
    s.core = Core::Vanilla;
    s.version = "1.20.1";
    inst.create(s, {});
    QTRY_COMPARE(bad.size(), 1);
    QVERIFY(!QDir(Paths::servers() + "/broken").exists());
}

void CoreTest::serverLifecycle()
{
    const ServerInfo s = makeServer("Life");
    ServerProcess p;
    QSignalSpy failed(&p, &ServerProcess::failed);
    p.start(s);
    QTRY_COMPARE(p.state(), ServerProcess::State::Running);
    p.sendCommand("/join");
    QTRY_COMPARE(p.players(), QStringList{"Steve"});
    p.sendCommand("fakechat"); // чат не должен притворяться входом игрока
    p.sendCommand("leave");
    QTRY_VERIFY(p.players().isEmpty());
    p.sendCommand("say a\nop hacker"); // перевод строки не должен стать второй командой
    p.stop();
    QTRY_COMPARE(p.state(), ServerProcess::State::Stopped);
    QVERIFY(failed.isEmpty());
    QFile args(s.dir + "/args.txt"), cmds(s.dir + "/commands.txt");
    QVERIFY(args.open(QIODevice::ReadOnly) && cmds.open(QIODevice::ReadOnly));
    QVERIFY(args.readAll().contains("-Xmx2048M"));
    const QByteArray c = cmds.readAll();
    QVERIFY(c.startsWith("join\n"));
    QVERIFY(!c.contains("\nop hacker"));
    p.start(s); // второй запуск после остановки
    QTRY_COMPARE(p.state(), ServerProcess::State::Running);
    p.sendCommand("stop"); // остановка из консоли не считается сбоем
    QTRY_COMPARE(p.state(), ServerProcess::State::Stopped);
    QVERIFY(failed.isEmpty());
}

void CoreTest::crashIsExplained()
{
    const ServerInfo s = makeServer("Crash");
    QFile f(s.dir + "/crash");
    QVERIFY(f.open(QIODevice::WriteOnly));
    ServerProcess p;
    QSignalSpy failed(&p, &ServerProcess::failed);
    p.start(s);
    QTRY_COMPARE(failed.size(), 1);
    QVERIFY(failed[0][0].toString().contains(QString::fromUtf8("памяти")));
}

void CoreTest::busyPortIsReported()
{
    const ServerInfo s = makeServer("Busy");
    QTcpServer other;
    QVERIFY(other.listen(QHostAddress::Any, quint16(Properties::load(s.propertiesPath()).value("server-port").toInt())));
    ServerProcess p;
    QSignalSpy failed(&p, &ServerProcess::failed);
    p.start(s);
    QCOMPARE(failed.size(), 1);
    QCOMPARE(p.state(), ServerProcess::State::Stopped);
}

void CoreTest::playitLinkCreateMoveUnlink()
{
    int polls = 0;
    int port = 0;
    bool created = false;
    const QByteArray key = QByteArray("ab").repeated(32);
    QByteArray claimCode;
    m_mock.routes["/claim/setup"] = [&](const QJsonObject &b, const QByteArray &) -> QByteArray {
        claimCode = b["code"].toString().toLatin1();
        return ++polls < 2 ? R"({"status":"success","data":"WaitingForUserVisit"})" : R"({"status":"success","data":"UserAccepted"})";
    };
    m_mock.routes["/claim/exchange"] = [&](const QJsonObject &b, const QByteArray &) -> QByteArray {
        return b["code"].toString().toLatin1() == claimCode
            ? "{\"status\":\"success\",\"data\":{\"secret_key\":\"" + key + "\"}}" : R"({"status":"fail","data":"CodeNotFound"})";
    };
    auto setPort = [&](const QJsonObject &config) {
        for (const QJsonValue &f : config["fields"].toArray())
            if (f["name"] == "local_port")
                port = f["value"].toString().toInt();
    };
    m_mock.routes["/v1/tunnels/create"] = [&](const QJsonObject &b, const QByteArray &) -> QByteArray {
        created = b["ports"]["details"] == "minecraft-java" && b["origin"]["data"]["agent_id"] == "agent-1";
        setPort(b["origin"]["data"]["config"].toObject());
        return R"({"status":"success","data":{"id":"t-1"}})";
    };
    m_mock.routes["/v1/tunnels/config"] = [&](const QJsonObject &b, const QByteArray &) -> QByteArray {
        setPort(b["new_config"].toObject());
        return R"({"status":"success","data":null})";
    };
    m_mock.routes["/v1/agents/rundata"] = [&](const QJsonObject &, const QByteArray &auth) -> QByteArray {
        if (auth != "Agent-Key " + key)
            return R"({"status":"error","data":{"type":"auth","message":"InvalidAgentKey"}})";
        const QByteArray t = !created ? "" : R"({"id":"t-1","tunnel_type":"minecraft-java","display_address":"cool.joinmc.link",
            "agent_config":{"fields":[{"name":"local_port","value":")" + QByteArray::number(port) + R"("}]},"disabled_reason":null})";
        return R"({"status":"success","data":{"agent_id":"agent-1","pending":[],"tunnels":[)" + t + "]}}";
    };

    {
        Playit p;
        QCOMPARE(p.state(), Playit::State::NotLinked);
        QSignalSpy linked(&p, &Playit::linked);
        p.beginLink();
        QVERIFY(QRegularExpression("/claim/[0-9a-f]{10}$").match(p.claimUrl().toString()).hasMatch());
        QTRY_COMPARE(linked.size(), 1);
        const auto perms = QFileInfo(Playit::secretPath()).permissions();
        QVERIFY(!(perms & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther)));
        p.open(25565);
        QTRY_COMPARE_WITH_TIMEOUT(p.state(), Playit::State::Online, 10000);
        QCOMPARE(p.address(), "cool.joinmc.link");
    }
    Playit p; // после перезапуска программы вход не нужен
    QCOMPARE(p.state(), Playit::State::Idle);
    p.open(25570); // другой сервер: тот же туннель переезжает на новый порт
    QTRY_COMPARE_WITH_TIMEOUT(p.state(), Playit::State::Online, 10000);
    QCOMPARE(port, 25570);
    QFile args(Paths::playitDir() + "/agent-args.txt");
    QVERIFY(args.open(QIODevice::ReadOnly));
    QVERIFY(!args.readAll().contains(key)); // ключ не светится в списке процессов
    p.unlink();
    QCOMPARE(p.state(), Playit::State::NotLinked);
    QVERIFY(!QFile::exists(Playit::secretPath()));
}

void CoreTest::playitFallsBackToSite()
{
    QFile f(Playit::secretPath());
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("secret_key = \"abcd\"\n");
    f.close();
    m_mock.json("/v1/agents/rundata", R"({"status":"success","data":{"agent_id":"a","pending":[],"tunnels":[]}})");
    m_mock.json("/v1/tunnels/create", R"({"status":"fail","data":"RequiresVerifiedAccount"})");
    Playit p;
    p.open(25565);
    QTRY_COMPARE_WITH_TIMEOUT(p.state(), Playit::State::NeedsTunnel, 20000);
    // Пользователь создал туннель на сайте: адрес подхватывается сам.
    m_mock.json("/v1/agents/rundata", R"({"status":"success","data":{"agent_id":"a","pending":[],"tunnels":[
        {"id":"t","tunnel_type":"minecraft-java","display_address":"mine.ply.gg:1234","agent_config":{"fields":[]}}]}})");
    QTRY_COMPARE_WITH_TIMEOUT(p.state(), Playit::State::Online, 10000);
    m_mock.json("/v1/agents/rundata", R"({"status":"error","data":{"type":"auth","message":"InvalidAgentKey"}})");
    p.open(25565);
    QTRY_COMPARE_WITH_TIMEOUT(p.state(), Playit::State::NotLinked, 10000);
    QVERIFY(!p.message().isEmpty());
}

QTEST_GUILESS_MAIN(CoreTest)
#include "test_core.moc"
