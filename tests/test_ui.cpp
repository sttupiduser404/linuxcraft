#include "MockHttp.h"
#include "core/Playit.h"
#include "core/Properties.h"
#include "core/VersionCatalog.h"
#include "ui/CreateDialog.h"
#include "ui/AddonsPage.h"
#include "ui/Language.h"
#include "ui/LoginWindow.h"
#include "ui/MainWindow.h"
#include "ui/ServerPage.h"
#include "ui/SettingsPage.h"
#include "ui/Theme.h"
#include "ui/VersionDialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QtTest>

// Путь пользователя целиком: создать сервер, поменять настройки, запустить, открыть друзьям.
// С переменной SHOTS=папка сохраняет снимки окон.
class UiTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;
    MockHttp m_mock;
    void shot(QWidget *w, const QString &name)
    {
        const QString dir = qEnvironmentVariable("SHOTS");
        QTest::qWait(60);
        if (!dir.isEmpty())
            w->grab().save(dir + "/" + name + ".png");
    }
    template <class T> T *find(QWidget *w, const QString &text)
    {
        for (T *b : w->findChildren<T *>())
            if (b->text() == text && b->isVisibleTo(w))
                return b;
        return nullptr;
    }
private slots:
    void initTestCase();
    void fullPath();
    void newTabs_data();
    void newTabs();
    void loginWindow();
};

void UiTest::initTestCase()
{
    qputenv("XDG_CONFIG_HOME", m_home.path().toUtf8() + "/config");
    qputenv("XDG_DATA_HOME", m_home.path().toUtf8());
    qputenv("no_proxy", "127.0.0.1");
    for (const char *e : {"LINUXCRAFT_MOJANG_BASE", "LINUXCRAFT_PAPER_BASE", "LINUXCRAFT_PLAYIT_API"})
        qputenv(e, m_mock.base().toUtf8());
    qputenv("LINUXCRAFT_PLAYIT_AGENT", TEST_DIR "/fake_agent.sh");
    const QByteArray jar = "PK jar";
    m_mock.json("/mc/game/version_manifest_v2.json", QString(R"({"versions":[{"id":"26.4.1","type":"release","url":"%1/v.json"}]})").arg(m_mock.base()));
    m_mock.json("/v.json", R"({"javaVersion":{"majorVersion":25}})");
    m_mock.json("/v3/projects/paper", R"({"versions":{"26.4":["26.4.1"],"1.21":["1.21.11"]}})");
    m_mock.json("/v3/projects/paper/versions/26.4.1/builds",
        QString(R"([{"id":11,"channel":"STABLE","downloads":{"server:default":{"url":"%1/s.jar","checksums":{"sha256":"%2"}}}}])")
            .arg(m_mock.base(), QString(QCryptographicHash::hash(jar, QCryptographicHash::Sha256).toHex())));
    m_mock.routes["/s.jar"] = [jar](auto &&...) { return jar; };
    m_mock.json("/v1/agents/rundata", R"({"status":"success","data":{"agent_id":"a","pending":[],"tunnels":[
        {"id":"t","tunnel_type":"minecraft-java","display_address":"test-server.example","agent_config":{"fields":[]}}]}})");
    QDir().mkpath(Paths::java() + "/25/bin");
    QFile::copy(TEST_DIR "/fake_java.sh", Paths::java() + "/25/bin/java");
    if (qEnvironmentVariableIsSet("TEST_FONT")) // проверить вёрстку с более широким шрифтом
        qApp->setFont(QFont(qEnvironmentVariable("TEST_FONT")));
    Theme::apply(*qApp);
}

void UiTest::fullPath()
{
    MainWindow w;
    w.show();
    shot(&w, "1-empty");

    VersionCatalog catalog;
    CreateDialog d(&catalog, &w);
    std::optional<ServerInfo> made;
    connect(&d, &CreateDialog::created, this, [&](const ServerInfo &s) { made = s; });
    d.show();
    auto *create = find<QPushButton>(&d, QString::fromUtf8("Создать"));
    QTRY_VERIFY(d.findChildren<QComboBox *>()[1]->count() == 2);
    QVERIFY(!create->isEnabled()); // без принятой лицензии нельзя
    find<QCheckBox>(&d, QString::fromUtf8("Я принимаю лицензию Minecraft"))->setChecked(true);
    QVERIFY(create->isEnabled());
    shot(&d, "2-create");
    create->click();
    QTRY_VERIFY(made);
    w.addServer(*made, true);
    ServerPage *page = w.current();
    QVERIFY(page);

    // настройки
    page->tabs()->setCurrentIndex(1);
    SettingsPage *settings = page->settings();
    auto *motd = settings->findChild<QLineEdit *>("motd");
    motd->selectAll();
    QTest::keyClicks(motd, "Friends only");
    find<QCheckBox>(settings, QString::fromUtf8("Белый список"))->setChecked(true);
    find<QCheckBox>(settings, QString::fromUtf8("Игроки могут бить друг друга"))->click();
    find<QCheckBox>(settings, QString::fromUtf8("Игроки могут бить друг друга"))->click();
    QVERIFY(settings->isDirty());
    shot(&w, "3-settings");
    for (int width : {820, 860, 900, 960, 1040}) { // ничего не обрезается ни на какой ширине
        w.resize(width, 700);
        QTest::qWait(50);
        QCOMPARE(settings->findChild<QScrollArea *>()->horizontalScrollBar()->maximum(), 0);
        for (QPushButton *b : settings->findChildren<QPushButton *>())
            QVERIFY(!b->isVisible() || b->width() >= b->sizeHint().width());
        if (width == 820)
            shot(&w, "3-settings-narrow");
    }
    find<QPushButton>(settings, QString::fromUtf8("Сохранить"))->click();
    const Properties saved = Properties::load(made->propertiesPath());
    QCOMPARE(saved.value("motd"), "Friends only");
    QCOMPARE(saved.value("white-list"), "true");
    QVERIFY(!saved.contains("difficulty")); // нетронутые параметры не навязываем
    find<QPushButton>(settings, QString::fromUtf8("Все параметры"))->click();
    shot(&w, "4-table");
    find<QPushButton>(settings, QString::fromUtf8("Основные"))->click();

    page->tabs()->setCurrentIndex(4);
    shot(&w, "5-share-unlinked");

    // запуск
    page->tabs()->setCurrentIndex(0);
    find<QPushButton>(page, QString::fromUtf8("Запустить"))->click();
    QTRY_COMPARE(page->process()->state(), ServerProcess::State::Running);
    page->process()->sendCommand("join");
    QTRY_COMPARE(page->process()->players().size(), 1);
    QFile cmds(made->dir + "/commands.txt");
    QVERIFY(cmds.open(QIODevice::ReadOnly));
    QVERIFY(cmds.readAll().startsWith("gamerule pvp ")); // PvP в новых версиях задаётся командой
    shot(&w, "6-console");

    // аккаунт уже привязан, адрес появляется сам
    find<QPushButton>(page, QString::fromUtf8("Остановить"))->click();
    QTRY_COMPARE(page->process()->state(), ServerProcess::State::Stopped);
    QFile key(Playit::secretPath());
    QVERIFY(key.open(QIODevice::WriteOnly));
    key.write("secret_key = \"abcd\"\n");
    key.close();
    MainWindow again; // как после перезапуска программы
    again.show();
    page = again.current();
    QVERIFY(page);
    page->tabs()->setCurrentIndex(4);
    find<QPushButton>(page, QString::fromUtf8("Запустить"))->click();
    QTRY_COMPARE_WITH_TIMEOUT(again.playit()->state(), Playit::State::Online, 10000);
    shot(&again, "7-share-online");
    find<QPushButton>(page, QString::fromUtf8("Остановить"))->click();
    QTRY_COMPARE(page->process()->state(), ServerProcess::State::Stopped);
    QCOMPARE(again.playit()->state(), Playit::State::Idle);
}

void UiTest::newTabs_data()
{
    QTest::addColumn<QString>("lang");
    QTest::newRow("ru") << "ru";
    QTest::newRow("en") << "en";
}

// Игроки, дополнения и смена версии на обоих языках. Кнопки не обрезаются в самом узком окне.
void UiTest::newTabs()
{
    QFETCH(QString, lang);
    qputenv("XDG_CONFIG_HOME", m_home.path().toUtf8() + "/config");
    qputenv("LINUXCRAFT_MODRINTH_BASE", m_mock.base().toUtf8());
    Language::choose(lang);
    m_mock.json("/v2/search", R"({"total_hits":1057,"hits":[
        {"project_id":"p1","title":"Test Plugin","description":"A demo entry from the test catalog","author":"tester","downloads":1185172},
        {"project_id":"p2","title":"Another <b>Test</b>","description":"A longer description that has to wrap onto the next line in a narrow window and still leave room for the button","author":"tester","downloads":82278}]})");
    m_mock.json("/v2/project/p1", R"({"title":"Test Plugin"})");
    m_mock.json("/v2/project/p1/version", QString(R"([{"id":"v","version_number":"1.0","version_type":"release","files":[{"url":"%1/s.jar",
        "filename":"test-%3.jar","primary":true,"hashes":{"sha512":"%2"}}],"dependencies":[]}])")
        .arg(m_mock.base(), QString(QCryptographicHash::hash("PK jar", QCryptographicHash::Sha512).toHex()), lang));

    ServerInfo s;
    s.name = "Tabs " + lang;
    s.core = Core::Paper;
    s.version = "1.21.11";
    s.build = "5";
    s.javaMajor = 25;
    s.share = false;
    s.dir = ServerStore::uniqueDir(s.name);
    QDir().mkpath(s.dir + "/world");
    for (auto [name, data] : std::initializer_list<std::pair<const char *, const char *>>{{"world/level.dat", "w"}, {"server.jar", "PK old"},
         {"ops.json", R"([{"name":"TestAdmin"}])"}, {"whitelist.json", R"([{"name":"TestAdmin"},{"name":"TestFriend"}])"},
         {"banned-players.json", R"([{"name":"TestGriefer"}])"}}) {
        QFile f(s.dir + "/" + name);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
    }
    QTcpServer probe;
    probe.listen(QHostAddress::Any);
    Properties p;
    p.set("server-port", QString::number(probe.serverPort()));
    p.save(s.propertiesPath());
    probe.close();
    MainWindow w; // раньше save(), чтобы сервер не попал в список дважды
    s.save();
    w.show();
    w.addServer(s, true);
    w.resize(w.minimumSize());
    ServerPage *page = w.current();
    page->process()->start(s);
    QTRY_COMPARE(page->process()->state(), ServerProcess::State::Running);
    page->process()->sendCommand("join");
    QTRY_COMPARE(page->process()->players().size(), 1);

    auto nothingClipped = [&](const QString &where) {
        QTest::qWait(60);
        for (QPushButton *b : w.findChildren<QPushButton *>())
            if (b->isVisible() && b->width() < b->minimumSizeHint().width())
                QFAIL(qPrintable(where + ": " + b->text()));
    };
    QCOMPARE(page->tabs()->count(), 5);
    for (int i = 0; i < 5; ++i) {
        page->tabs()->setCurrentIndex(i);
        nothingClipped(QString("%1 tab %2").arg(lang).arg(i));
    }
    page->tabs()->setCurrentIndex(2);
    shot(&w, lang + "-players");
    find<QPushButton>(page, lang == "ru" ? QString::fromUtf8("Разбанить") : "Unban")->click();
    QTRY_VERIFY([&] {
        QFile cmds(s.dir + "/commands.txt");
        return cmds.open(QIODevice::ReadOnly) && cmds.readAll().contains("pardon TestGriefer");
    }());

    page->tabs()->setCurrentIndex(3);
    const QString install = lang == "ru" ? QString::fromUtf8("Установить") : "Install";
    QTRY_VERIFY(find<QPushButton>(page->addons(), install));
    shot(&w, lang + "-catalog");
    find<QPushButton>(page->addons(), install)->click();
    QTRY_VERIFY(QFile::exists(s.dir + "/plugins/test-" + lang + ".jar"));
    page->process()->stop();
    QTRY_COMPARE(page->process()->state(), ServerProcess::State::Stopped);
    page->openAddons();
    shot(&w, lang + "-installed");
    nothingClipped(lang + " installed");

    // Смена версии: страница пересобирается и показывает, что плагин стоял для старой версии.
    emit page->settings()->versionRequested();
    auto *d = w.findChild<VersionDialog *>();
    QVERIFY(d);
    auto *box = d->findChild<QComboBox *>();
    QTRY_COMPARE(box->count(), 2); // 26.4.1 и текущая
    shot(d, lang + "-version");
    find<QPushButton>(d, lang == "ru" ? QString::fromUtf8("Сменить версию") : "Change version")->click();
    QTRY_VERIFY(w.current() != page && w.current()->server().version == "26.4.1");
    QTest::qWait(100);
    shot(&w, lang + "-after");
    QCOMPARE(w.current()->tabs()->currentIndex(), 3);
    Language::choose("ru");
}

// Окно открывает страницу привязки и закрывается само, когда привязка подтверждена.
void UiTest::loginWindow()
{
    if (!LoginWindow::hasWebView())
        QSKIP("собрано без Qt WebEngine");
    qputenv("LINUXCRAFT_PLAYIT_SITE", m_mock.base().toUtf8());
    m_mock.json("/claim/setup", R"({"status":"success","data":"WaitingForUser"})");
    m_mock.json("/claim/exchange", R"({"status":"success","data":{"secret_key":"abcd"}})");
    Playit p;
    p.unlink();
    p.beginLink();
    const QString page = p.claimUrl().path();
    m_mock.json(page, "<h1>claim</h1>");
    QPointer<LoginWindow> window = new LoginWindow(&p, p.claimUrl());
    window->show();
    QTRY_VERIFY_WITH_TIMEOUT(m_mock.requests.contains(page), 20000);
    QVERIFY(window);
    m_mock.json("/claim/setup", R"({"status":"success","data":"UserAccepted"})");
    QTRY_VERIFY_WITH_TIMEOUT(window.isNull(), 10000);
    QVERIFY(p.isLinked());
}

QTEST_MAIN(UiTest)
#include "test_ui.moc"
