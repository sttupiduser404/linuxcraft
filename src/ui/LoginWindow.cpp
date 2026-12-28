#include "LoginWindow.h"
#include "Theme.h"
#include "core/Playit.h"
#include "core/ServerStore.h"
#include <QApplication>
#include <QDesktopServices>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <unistd.h>

#ifdef LINUXCRAFT_WEBVIEW
#include <QWebEngineCookieStore>
#include <QWebEngineNewWindowRequest>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineView>

namespace {
QWebEngineProfile *siteProfile()
{
    static QWebEngineProfile *p = [] {
        auto *prof = new QWebEngineProfile("playit", qApp);
        prof->setPersistentStoragePath(Paths::webProfile());
        prof->setCachePath(Paths::webProfile() + "/cache");
        prof->setPersistentCookiesPolicy(QWebEngineProfile::AllowPersistentCookies);
        return prof;
    }();
    return p;
}

class Page : public QWebEnginePage {
public:
    Page(QObject *parent, std::function<void()> onGoogle)
        : QWebEnginePage(siteProfile(), parent), m_onGoogle(std::move(onGoogle)) {}

protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType, bool mainFrame) override
    {
        if (mainFrame && url.host() == "accounts.google.com") {
            QMetaObject::invokeMethod(this, [this] { m_onGoogle(); }, Qt::QueuedConnection);
            return false;
        }
        return !mainFrame || url.scheme() == "https" || url.scheme() == "http" || url.scheme() == "about";
    }

private:
    std::function<void()> m_onGoogle;
};
}
#endif

bool LoginWindow::hasWebView()
{
#ifdef LINUXCRAFT_WEBVIEW
    static const bool usable = [] {
        if (qEnvironmentVariableIsSet("QTWEBENGINE_DISABLE_SANDBOX"))
            return true;
        auto sysctl = [](const char *path) {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
        };
        if (geteuid() == 0 || sysctl("/proc/sys/kernel/unprivileged_userns_clone") == "0")
            return false;
        // Ubuntu 23.10+ разрешает песочницу только программам с профилем AppArmor.
        // У системного Qt профиль есть, у движка внутри AppImage его нет.
        return !(qEnvironmentVariableIsSet("APPIMAGE")
                 && sysctl("/proc/sys/kernel/apparmor_restrict_unprivileged_userns") == "1");
    }();
    return usable;
#else
    return false;
#endif
}

void LoginWindow::forgetSession()
{
#ifdef LINUXCRAFT_WEBVIEW
    if (!hasWebView())
        return;
    siteProfile()->cookieStore()->deleteAllCookies();
    siteProfile()->clearHttpCache();
#endif
}

void LoginWindow::probe(std::function<void(bool)> done)
{
#ifdef LINUXCRAFT_WEBVIEW
    if (hasWebView()) {
        auto *page = new QWebEnginePage(qApp);
        QObject::connect(page, &QWebEnginePage::loadFinished, page, [page, done](bool ok) {
            page->deleteLater();
            QTimer::singleShot(0, qApp, [done, ok] { done(ok); });
        });
        page->setHtml("<p>ok</p>");
        return;
    }
#endif
    done(false);
}

LoginWindow::LoginWindow(Playit *playit, const QUrl &url, QWidget *parent) : QDialog(parent), m_url(url)
{
    setWindowTitle(tr("playit.gg"));
    setAttribute(Qt::WA_DeleteOnClose);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);

    auto *top = new QHBoxLayout;
    m_host = Theme::label(url.host(), "muted");
    m_host->setToolTip(tr("Сайт, который сейчас открыт"));
    auto *external = Theme::button(tr("Открыть в браузере"));
    auto *cancel = Theme::button(tr("Закрыть"));
    external->setAutoDefault(false);
    cancel->setAutoDefault(false);
    top->addWidget(m_host, 1);
    top->addWidget(external);
    top->addWidget(cancel);
    root->addLayout(top);

    m_note = Theme::label({}, "warn");
    m_note->setWordWrap(true);
    m_note->hide();
    root->addWidget(m_note);

    connect(cancel, &QPushButton::clicked, this, &QDialog::close);
    connect(external, &QPushButton::clicked, this, [this] {
        openExternally(tr("Заверши вход в браузере. Это окно закроется само."));
    });
    connect(playit, &Playit::changed, this, [this, playit] {
        const auto s = playit->state();
        if (s != Playit::State::Linking && s != Playit::State::NeedsTunnel && s != Playit::State::Connecting)
            accept();
    });
    connect(this, &QDialog::finished, playit, &Playit::cancelLink);

    if (!hasWebView()) {
        setMinimumWidth(460);
        openExternally(tr("Страница открыта в браузере. Войди там, и это окно закроется само."));
        return;
    }
#ifdef LINUXCRAFT_WEBVIEW
    resize(980, 760);
    auto *view = new QWebEngineView(this);
    auto *page = new Page(view, [this] {
        openExternally(tr("Google не разрешает вход во встроенном окне, поэтому страница открыта в браузере. "
                          "Войди там, и это окно закроется само."));
    });
    view->setPage(page);
    // Окна входа через Discord и подобные открываем здесь же.
    connect(page, &QWebEnginePage::newWindowRequested, page, [page](QWebEngineNewWindowRequest &r) { r.openIn(page); });
    connect(page, &QWebEnginePage::urlChanged, this, [this](const QUrl &u) { m_host->setText(u.host()); });
    connect(page, &QWebEnginePage::loadFinished, this, [this](bool ok) {
        if (!ok && m_note->isHidden()) {
            m_note->setText(tr("Страница не загрузилась. Проверь интернет или открой её в браузере."));
            m_note->show();
        } else if (ok && !m_note->property("sticky").toBool()) {
            m_note->hide();
        }
    });
    root->addWidget(view, 1);
    view->load(url);
#endif
}

void LoginWindow::openExternally(const QString &why)
{
    m_note->setProperty("sticky", true);
    m_note->setText(QDesktopServices::openUrl(m_url)
                        ? why : tr("Не получилось открыть браузер. Открой ссылку сам: %1").arg(m_url.toString()));
    m_note->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_note->show();
}
