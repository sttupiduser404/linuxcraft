#include "MockHttp.h"
#include "core/Playit.h"
#include "core/Properties.h"
#include "core/VersionCatalog.h"
#include "ui/CreateDialog.h"
#include "ui/LoginWindow.h"
#include "ui/MainWindow.h"
#include "ui/ServerPage.h"
#include "ui/SettingsPage.h"
#include "ui/Theme.h"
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
    void loginWindow();
};

void UiTest::initTestCase()
{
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
    for (int width : {760, 830, 900, 960, 1040}) { // ничего не обрезается ни на какой ширине
        w.resize(width, 700);
        QTest::qWait(50);
        QCOMPARE(settings->findChild<QScrollArea *>()->horizontalScrollBar()->maximum(), 0);
        for (QPushButton *b : settings->findChildren<QPushButton *>())
            QVERIFY(!b->isVisible() || b->width() >= b->sizeHint().width());
        if (width == 760)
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

    page->tabs()->setCurrentIndex(2);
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
    page->tabs()->setCurrentIndex(2);
    find<QPushButton>(page, QString::fromUtf8("Запустить"))->click();
    QTRY_COMPARE_WITH_TIMEOUT(again.playit()->state(), Playit::State::Online, 10000);
    shot(&again, "7-share-online");
    find<QPushButton>(page, QString::fromUtf8("Остановить"))->click();
    QTRY_COMPARE(page->process()->state(), ServerProcess::State::Stopped);
    QCOMPARE(again.playit()->state(), Playit::State::Idle);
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
