#include "SharePage.h"
#include "LoginWindow.h"
#include "Theme.h"
#include "core/Playit.h"
#include "core/Properties.h"
#include <QCheckBox>
#include <QClipboard>
#include <QGuiApplication>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkInterface>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

static bool isPrivate(const QHostAddress &a)
{
    return a.isInSubnet(QHostAddress("192.168.0.0"), 16) || a.isInSubnet(QHostAddress("10.0.0.0"), 8)
           || a.isInSubnet(QHostAddress("172.16.0.0"), 12);
}

static QString lanAddress()
{
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
        const auto f = i.flags();
        if (!(f & QNetworkInterface::IsRunning) || (f & QNetworkInterface::IsLoopBack)
            || (i.type() != QNetworkInterface::Ethernet && i.type() != QNetworkInterface::Wifi)
            || i.name().startsWith("docker") || i.name().startsWith("veth") || i.name().startsWith("br-")
            || i.name().startsWith("virbr"))
            continue;
        for (const QNetworkAddressEntry &e : i.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && isPrivate(e.ip()))
                return e.ip().toString();
    }
    return {};
}

SharePage::SharePage(const ServerInfo &server, Playit *playit, QWidget *parent)
    : QWidget(parent), m_server(server), m_playit(playit)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 20, 0, 0);
    root->setSpacing(10);
    m_title = Theme::label({}, "heading");
    m_address = Theme::label({}, "address");
    m_address->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_text = Theme::label({}, "muted");
    m_text->setWordWrap(true);
    m_action = Theme::button({}, "primary");
    m_copy = Theme::button(tr("Скопировать адрес"), "primary");
    root->addWidget(m_title);
    root->addWidget(m_address);
    root->addWidget(m_text);
    auto *row = new QHBoxLayout;
    row->addWidget(m_action);
    row->addWidget(m_copy);
    row->addStretch();
    root->addLayout(row);

    m_share = new QCheckBox(tr("Открывать доступ, когда запускается этот сервер"));
    m_share->setChecked(server.share);
    root->addSpacing(12);
    root->addWidget(m_share);

    m_local = Theme::label({}, "muted");
    m_local->setWordWrap(true);
    m_local->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(m_local);
    root->addStretch();

    m_unlink = Theme::button(tr("Отвязать аккаунт playit.gg"), "danger");
    auto *bottom = new QHBoxLayout;
    bottom->addWidget(m_unlink);
    bottom->addStretch();
    root->addLayout(bottom);

    connect(playit, &Playit::changed, this, &SharePage::refresh);
    connect(m_share, &QCheckBox::toggled, this, &SharePage::shareToggled);
    connect(m_copy, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_playit->address());
        m_copy->setText(tr("Скопировано"));
        QTimer::singleShot(1500, m_copy, [this] { m_copy->setText(tr("Скопировать адрес")); });
    });
    connect(m_action, &QPushButton::clicked, this, [this] {
        const auto s = m_playit->state();
        if (!m_playit->isLinked() || (s == Playit::State::Failed && !m_owner))
            link();
        else if (s == Playit::State::NeedsTunnel)
            (new LoginWindow(m_playit, Playit::tunnelsUrl(), window()))->open();
        else if (s == Playit::State::Linking)
            (new LoginWindow(m_playit, m_playit->claimUrl(), window()))->open();
        else
            emit openTunnelRequested();
    });
    connect(m_unlink, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Отвязать аккаунт?"),
                tr("Программа забудет ключ и вход в playit.gg. Туннель останется в твоём аккаунте на сайте.")) != QMessageBox::Yes)
            return;
        m_playit->unlink();
        LoginWindow::forgetSession();
    });
    refresh();
}

void SharePage::link()
{
    m_playit->beginLink();
    (new LoginWindow(m_playit, m_playit->claimUrl(), window()))->open();
}

void SharePage::setRuntime(bool running, bool owner, int port)
{
    m_running = running;
    m_owner = owner;
    m_port = port;
    refresh();
}

void SharePage::refresh()
{
    const auto s = m_playit->state();
    const bool online = s == Playit::State::Online && m_owner;
    m_address->setVisible(online);
    m_copy->setVisible(online);
    m_action->show();
    m_action->setEnabled(true);
    m_unlink->setVisible(m_playit->isLinked());
    m_share->setVisible(m_playit->isLinked());

    if (s == Playit::State::Linking) {
        m_title->setText(tr("Жду подтверждения"));
        m_text->setText(m_playit->message());
        m_action->setText(tr("Открыть окно входа"));
    } else if (!m_playit->isLinked()) {
        m_title->setText(tr("Позови друзей"));
        m_text->setText(tr("Привяжи бесплатный аккаунт playit.gg, и у сервера появится адрес, по которому зайдёт кто угодно. "
                           "Настраивать роутер не нужно, привязка делается один раз.")
                        + (m_playit->message().isEmpty() ? QString() : "\n\n" + m_playit->message()));
        m_action->setText(tr("Привязать аккаунт"));
    } else if (online) {
        m_title->setText(tr("Сервер открыт. Отправь друзьям адрес"));
        m_address->setText(m_playit->address());
        m_text->setText(tr("В игре: Сетевая игра, затем Добавить сервер."));
        m_action->hide();
    } else if (s == Playit::State::Failed && (m_owner || !m_running)) {
        m_title->setText(tr("Доступ не открылся"));
        m_text->setText(m_playit->message());
        m_action->setText(m_owner ? tr("Попробовать снова") : tr("Привязать заново"));
    } else if (!m_running) {
        m_title->setText(tr("Аккаунт привязан"));
        m_text->setText(m_server.share ? tr("Запусти сервер, и здесь появится адрес для друзей.")
                                       : tr("Доступ для этого сервера выключен. Он виден только в твоей сети."));
        m_action->hide();
    } else if (m_owner && s == Playit::State::NeedsTunnel) {
        m_title->setText(tr("Остался один шаг"));
        m_text->setText(m_playit->message());
        m_action->setText(tr("Открыть playit.gg"));
    } else if (m_owner) {
        m_title->setText(tr("Открываю доступ"));
        m_text->setText(m_playit->message());
        m_action->hide();
    } else {
        m_title->setText(tr("Доступ закрыт"));
        m_text->setText(tr("Адрес один на аккаунт. Если им пользуется другой сервер, он переключится на этот."));
        m_action->setText(tr("Открыть доступ"));
    }

    const QString lan = lanAddress();
    const QString port = m_port == 25565 ? QString() : ":" + QString::number(m_port);
    m_local->setText(tr("Ты и друзья в домашней сети: сервер сам появится в списке «Сетевая игра».\nЕсли не появился, добавь по адресу: localhost%1").arg(port)
                     + (lan.isEmpty() ? QString() : tr("\nАдрес для домашней сети: %1%2").arg(lan, port)));
}
