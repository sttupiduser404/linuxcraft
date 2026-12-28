// Настоящие сервисы: списки версий, ссылки на серверы, Java и привязка playit.
// Сам сервер Minecraft не скачивается и не запускается: для этого нужно принять EULA.
#include "core/Addons.h"
#include "core/JavaRuntime.h"
#include "core/Playit.h"
#include "core/VersionCatalog.h"
#include <QNetworkReply>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

class OnlineTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;
private slots:
    void initTestCase() { qputenv("XDG_DATA_HOME", m_home.path().toUtf8()); }
    void catalog_data()
    {
        QTest::addColumn<int>("core");
        for (Core c : kAllCores)
            QTest::newRow(qPrintable(coreId(c))) << int(c);
    }
    void catalog()
    {
        QFETCH(int, core);
        VersionCatalog c;
        QStringList versions;
        QString error;
        bool done = false;
        c.versions(Core(core), [&](const QStringList &v, const QString &e) { versions = v; error = e; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT(done, 40000);
        QVERIFY2(error.isEmpty() && versions.size() > 5, qPrintable(error));
        ServerArtifact a;
        done = false;
        c.resolve(Core(core), versions.first(), [&](const ServerArtifact &r, const QString &e) { a = r; error = e; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT(done, 60000);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        qInfo().noquote() << versions.first() << "сборка" << a.build << "Java" << a.javaMajor << a.url.toString();
        QCOMPARE(a.url.scheme(), "https");
        QVERIFY(Core(core) == Core::Fabric || !a.checksum.hex.isEmpty());
        QNetworkAccessManager net;
        QNetworkRequest req(a.url);
        req.setHeader(QNetworkRequest::UserAgentHeader, "LinuxCraft-test (" LINUXCRAFT_CONTACT ")");
        QNetworkReply *head = net.head(req);
        QTRY_VERIFY_WITH_TIMEOUT(head->isFinished(), 40000);
        QVERIFY2(head->error() == QNetworkReply::NoError, qPrintable(head->errorString()));
        if (Core(core) == Core::Forge || Core(core) == Core::NeoForge) {
            // Сервер запускается через unix_args.txt: убеждаемся, что установщик его кладёт. Сам установщик не запускаем.
            Http http;
            const QString path = m_home.filePath(coreId(Core(core)) + "-installer.jar");
            done = false;
            http.download(a.url, path, a.checksum, {}, [&](const QString &e) { error = e; done = true; });
            QTRY_VERIFY_WITH_TIMEOUT(done, 90000);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            QFile jar(path);
            QVERIFY(jar.open(QIODevice::ReadOnly));
            QVERIFY(jar.readAll().contains("unix_args.txt"));
        }
    }
    void modrinth_data()
    {
        QTest::addColumn<int>("core");
        QTest::addColumn<QString>("version");
        QTest::addColumn<QString>("project");
        QTest::newRow("paper") << int(Core::Paper) << "1.21.11" << "simple-voice-chat";
        QTest::newRow("fabric") << int(Core::Fabric) << "1.21.11" << "lithium";
        QTest::newRow("forge") << int(Core::Forge) << "1.20.1" << "simple-voice-chat";
        QTest::newRow("neoforge") << int(Core::NeoForge) << "1.21.1" << "lithium";
    }
    void modrinth()
    {
        QFETCH(int, core);
        QFETCH(QString, version);
        QFETCH(QString, project);
        ServerInfo s;
        s.core = Core(core);
        s.version = version;
        s.dir = m_home.filePath("addons-" + coreId(s.core));
        QDir().mkpath(s.dir);
        Addons a(s);
        QList<CatalogAddon> found;
        QString error;
        bool done = false;
        a.search("", 0, [&](const QList<CatalogAddon> &f, int, const QString &e) { found = f; error = e; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT(done, 40000);
        QVERIFY2(error.isEmpty() && found.size() == 20, qPrintable(error));
        qInfo().noquote() << found[0].title << found[1].title << found[2].title;
        done = false;
        a.install(project, [&](const QStringList &, const QString &e) { error = e; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT(done, 90000);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(!a.installed().isEmpty());
        qInfo().noquote() << a.installed()[0].file;
    }
    void java()
    {
        JavaRuntime j;
        QString path, error;
        qputenv("PATH", "/usr/bin:/bin");
        j.ensure(25, {}, [&](const QString &p, const QString &e) { path = p; error = e; });
        QTRY_VERIFY_WITH_TIMEOUT(!path.isEmpty() || !error.isEmpty(), 180000);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QProcess p;
        p.start(path, {"-version"});
        QVERIFY(p.waitForFinished(20000));
        QCOMPARE(JavaRuntime::parseMajor(p.readAllStandardError()), 25);
    }
    void playitAcceptsClaimCode()
    {
        Playit p;
        p.beginLink();
        const QString waiting = p.message();
        QTest::qWait(8000); // несколько опросов подряд
        QCOMPARE(p.message(), waiting); // при отказе или сбое сообщение меняется
        QCOMPARE(p.state(), Playit::State::Linking);
        p.cancelLink();
    }
};
QTEST_GUILESS_MAIN(OnlineTest)
#include "test_online.moc"
