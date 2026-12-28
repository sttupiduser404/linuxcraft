#include "ServerPage.h"
#include "AddonsPage.h"
#include "PlayersPage.h"
#include "SettingsPage.h"
#include "SharePage.h"
#include "Theme.h"
#include "core/Playit.h"
#include <QDesktopServices>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabBar>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>

ServerPage::ServerPage(const ServerInfo &server, Playit *playit, QWidget *parent)
    : QWidget(parent), m_server(server), m_playit(playit), m_process(new ServerProcess(this))
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 20);
    root->setSpacing(12);

    auto *head = new QHBoxLayout;
    auto *names = new QVBoxLayout;
    names->setSpacing(4);
    auto *title = Theme::label(server.name, "title");
    title->setTextFormat(Qt::PlainText);
    m_status = new QLabel;
    m_details = Theme::label({}, "muted");
    m_details->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *sub = new QHBoxLayout;
    sub->setSpacing(10);
    sub->addWidget(m_status);
    sub->addWidget(m_details, 1);
    names->addWidget(title);
    names->addLayout(sub);
    auto *folder = Theme::button(tr("Папка"));
    folder->setToolTip(tr("Мир, плагины и моды лежат здесь"));
    m_power = Theme::button({}, "primary");
    m_power->setMinimumWidth(130);
    head->addLayout(names, 1);
    head->addWidget(folder, 0, Qt::AlignVCenter);
    head->addWidget(m_power, 0, Qt::AlignVCenter);
    root->addLayout(head);

    m_problem = Theme::label({}, "warn");
    m_problem->setWordWrap(true);
    m_problem->hide();
    root->addWidget(m_problem);

    m_tabs = new QTabWidget;
    m_tabs->setDocumentMode(true);
    m_tabs->tabBar()->setDrawBase(false);
    auto *consoleTab = new QWidget;
    auto *cl = new QVBoxLayout(consoleTab);
    cl->setContentsMargins(0, 12, 0, 0);
    m_console = new QPlainTextEdit;
    m_console->setObjectName("console");
    m_console->setReadOnly(true);
    m_console->setMaximumBlockCount(5000);
    m_console->setPlaceholderText(tr("Здесь появится журнал сервера"));
    m_input = new QLineEdit;
    m_input->setPlaceholderText(tr("Команда, например: op Ник"));
    m_input->installEventFilter(this);
    cl->addWidget(m_console, 1);
    cl->addWidget(m_input);
    m_settings = new SettingsPage(server);
    m_share = new SharePage(server, playit);
    m_tabs->addTab(consoleTab, tr("Консоль"));
    m_tabs->addTab(m_settings, tr("Настройки"));
    m_tabs->addTab(new PlayersPage(server, m_process), tr("Игроки"));
    if (!server.addonsDir().isEmpty()) {
        m_addons = new AddonsPage(server);
        m_tabs->addTab(m_addons, AddonsPage::tabTitle(server.core));
    }
    m_tabs->addTab(m_share, tr("Друзья"));
    root->addWidget(m_tabs, 1);

    connect(folder, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_server.dir)); });
    connect(m_power, &QPushButton::clicked, this, &ServerPage::toggle);
    connect(m_input, &QLineEdit::returnPressed, this, [this] {
        const QString c = m_input->text().trimmed();
        if (c.isEmpty())
            return;
        m_console->appendPlainText("> " + c);
        m_process->sendCommand(c);
        if (m_history.isEmpty() || m_history.last() != c)
            m_history << c;
        m_historyPos = int(m_history.size());
        m_input->clear();
    });
    connect(m_process, &ServerProcess::line, m_console, &QPlainTextEdit::appendPlainText);
    connect(m_process, &ServerProcess::stateChanged, this, &ServerPage::onState);
    connect(m_process, &ServerProcess::playersChanged, this, &ServerPage::updateHeader);
    connect(m_process, &ServerProcess::failed, this, &ServerPage::showProblem);
    connect(m_process, &ServerProcess::ready, this, [this] {
        if (m_server.pendingPvp && m_server.usesGameRules()) {
            m_process->sendCommand(QString("gamerule pvp %1").arg(*m_server.pendingPvp ? "true" : "false"));
            m_server.pendingPvp.reset(); // дальше правило живёт в мире и может меняться в игре
            m_server.save();
            m_settings->reloadIfClean();
        }
    });
    connect(m_process, &ServerProcess::stopTakesLong, this, [this] {
        if (QMessageBox::question(this, tr("Сервер не отвечает"),
                tr("Сервер останавливается дольше минуты. Закрыть его принудительно? Последние изменения мира могут пропасть."))
                == QMessageBox::Yes && isRunning())
            m_process->kill();
    });
    connect(m_settings, &SettingsPage::serverChanged, this, [this](const ServerInfo &s) {
        m_server = s;
        m_share->setServer(s);
    });
    connect(m_settings, &SettingsPage::versionRequested, this, [this] {
        if (!m_settings->isDirty() || m_settings->save())
            emit versionRequested(this);
    });
    connect(m_settings, &SettingsPage::deleteRequested, this, [this] { emit deleteRequested(this); });
    connect(m_share, &SharePage::shareToggled, this, [this](bool on) {
        m_server.share = on;
        m_server.save();
        m_settings->updateServer(m_server);
        m_share->setServer(m_server);
        if (!isRunning())
            return;
        if (on)
            emit tunnelRequested(this);
        else
            emit tunnelReleased(this);
    });
    connect(m_share, &SharePage::openTunnelRequested, this, [this] { emit tunnelRequested(this); });
    connect(playit, &Playit::changed, this, &ServerPage::updateHeader);
    onState(ServerProcess::State::Stopped);
}

void ServerPage::toggle()
{
    if (isRunning()) {
        m_process->stop();
        return;
    }
    if (m_settings->isDirty()) {
        const auto a = QMessageBox::question(this, tr("Сохранить настройки?"),
            tr("Есть несохранённые настройки. Сохранить их перед запуском?"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (a == QMessageBox::Cancel || (a == QMessageBox::Save && !m_settings->save()))
            return;
    }
    m_problem->hide();
    m_console->clear();
    m_process->start(m_server);
}

void ServerPage::onState(ServerProcess::State s)
{
    using S = ServerProcess::State;
    m_power->setText(s == S::Stopped ? tr("Запустить") : s == S::Stopping ? tr("Останавливаю…") : tr("Остановить"));
    m_power->setEnabled(s != S::Stopping);
    Theme::restyle(m_power, "kind", s == S::Stopped ? "primary" : "");
    m_input->setEnabled(s == S::Running);
    m_settings->setRunning(s != S::Stopped);
    if (m_addons)
        m_addons->setRunning(s != S::Stopped);
    if (s == S::Starting && m_server.share)
        emit tunnelRequested(this);
    if (s == S::Stopped)
        emit tunnelReleased(this);
    m_share->setRuntime(s != S::Stopped, m_owner, m_process->port());
    updateHeader();
    emit stateChanged();
}

void ServerPage::openAddons()
{
    if (!m_addons)
        return;
    m_tabs->setCurrentWidget(m_addons);
    m_addons->showInstalled();
}

void ServerPage::setTunnelOwner(bool owner)
{
    m_owner = owner;
    m_share->setRuntime(isRunning(), owner, m_process->port());
    updateHeader();
}

void ServerPage::updateHeader()
{
    using S = ServerProcess::State;
    const S s = m_process->state();
    m_status->setText(s == S::Stopped     ? tr("Остановлен")
                      : s == S::Preparing ? tr("Готовлю Java")
                      : s == S::Starting  ? tr("Запускается")
                      : s == S::Running   ? tr("Работает")
                                          : tr("Сохраняет мир"));
    Theme::restyle(m_status, "state", s == S::Running ? "on" : s == S::Stopped ? "off" : "busy");
    QStringList d{QString("%1 %2").arg(coreTitle(m_server.core), m_server.version)};
    if (s == S::Running) {
        const QStringList p = m_process->players();
        d << (p.isEmpty() ? tr("никого нет") : p.size() == 1 ? tr("в игре: %1").arg(p.first())
                                                          : tr("в игре: %1").arg(p.size()));
        m_details->setToolTip(p.join(", "));
    }
    if (m_owner && m_playit->state() == Playit::State::Online)
        d << m_playit->address();
    m_details->setText(d.join("   "));
}

void ServerPage::showProblem(const QString &text)
{
    m_problem->setText(text);
    m_problem->show();
}

bool ServerPage::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_input && e->type() == QEvent::KeyPress && !m_history.isEmpty()) {
        const int key = static_cast<QKeyEvent *>(e)->key();
        if (key == Qt::Key_Up || key == Qt::Key_Down) {
            m_historyPos = qBound(0, m_historyPos + (key == Qt::Key_Up ? -1 : 1), int(m_history.size()));
            m_input->setText(m_history.value(m_historyPos));
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}
