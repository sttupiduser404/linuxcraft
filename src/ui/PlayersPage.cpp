#include "PlayersPage.h"
#include "Theme.h"
#include "core/Properties.h"
#include "core/ServerProcess.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>

PlayersPage::PlayersPage(const ServerInfo &server, ServerProcess *process, QWidget *parent)
    : QWidget(parent), m_server(server), m_process(process), m_timer(new QTimer(this))
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 12, 0, 0);
    root->setSpacing(10);
    auto *top = new QHBoxLayout;
    m_name = new QLineEdit;
    m_name->setPlaceholderText(tr("Ник игрока"));
    m_name->setMaxLength(17);
    m_allow = Theme::button(tr("В белый список"));
    m_op = Theme::button(tr("Сделать админом"));
    top->addWidget(m_name, 1);
    top->addWidget(m_allow);
    top->addWidget(m_op);
    root->addLayout(top);

    auto *info = new QHBoxLayout;
    m_note = Theme::label({}, "muted");
    m_note->setWordWrap(true);
    m_whitelist = Theme::button({});
    info->addWidget(m_note, 1);
    info->addWidget(m_whitelist, 0, Qt::AlignTop);
    root->addLayout(info);

    auto *inner = new QWidget;
    auto *il = new QVBoxLayout(inner);
    il->setContentsMargins(0, 0, 12, 0);
    m_rows = new QVBoxLayout;
    m_rows->setSpacing(8);
    il->addLayout(m_rows);
    il->addStretch();
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(inner);
    root->addWidget(scroll, 1);

    auto withName = [this](const QString &format) {
        const QString name = m_name->text().trimmed();
        if (!Players::validName(name) || !m_running)
            return;
        command(format.arg(name));
        m_name->clear();
    };
    connect(m_allow, &QPushButton::clicked, this, [withName] { withName("whitelist add %1"); });
    connect(m_op, &QPushButton::clicked, this, [withName] { withName("op %1"); });
    connect(m_name, &QLineEdit::textChanged, this, [this](const QString &t) {
        const bool ok = m_running && Players::validName(t.trimmed());
        m_allow->setEnabled(ok);
        m_op->setEnabled(ok);
    });
    connect(m_whitelist, &QPushButton::clicked, this, [this] {
        command(m_whitelist->property("on").toBool() ? "whitelist off" : "whitelist on");
    });
    connect(process, &ServerProcess::stateChanged, this, &PlayersPage::refresh);
    connect(process, &ServerProcess::playersChanged, this, &PlayersPage::refresh);
    // Сервер сам переписывает файлы списков, поэтому пока вкладка открыта, перечитываем их.
    m_timer->setInterval(1500);
    connect(m_timer, &QTimer::timeout, this, [this] {
        if (isVisible())
            refresh();
        else
            m_timer->stop();
    });
    refresh();
}

void PlayersPage::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    refresh();
    m_timer->start();
}

void PlayersPage::command(const QString &text)
{
    m_process->sendCommand(text);
    QTimer::singleShot(400, this, &PlayersPage::refresh);
}

void PlayersPage::refresh()
{
    const bool running = m_process->state() == ServerProcess::State::Running;
    const bool whitelist = Properties::load(m_server.propertiesPath()).value("white-list") == "true";
    const QList<PlayerInfo> players = Players::read(m_server.dir, m_process->players());
    m_note->setText(!running    ? tr("Запусти сервер, чтобы менять списки.")
                    : whitelist ? tr("Белый список включён: зайти могут только те, кто в нём.")
                                : tr("Белый список выключен: зайти может любой, кто знает адрес."));
    m_whitelist->setText(whitelist ? tr("Выключить") : tr("Включить"));
    m_whitelist->setProperty("on", whitelist);
    m_whitelist->setVisible(running);
    if (m_built && players == m_players && running == m_running)
        return; // не перестраиваем кнопки под курсором
    m_players = players;
    m_running = running;
    m_built = true;
    m_name->setEnabled(running);
    emit m_name->textChanged(m_name->text());
    rebuild(players, running);
}

void PlayersPage::rebuild(const QList<PlayerInfo> &players, bool running)
{
    while (QLayoutItem *item = m_rows->takeAt(0)) {
        if (item->widget()) {
            item->widget()->hide();
            item->widget()->deleteLater(); // сигнал мог прийти от кнопки в этой строке
        }
        delete item;
    }
    if (players.isEmpty())
        m_rows->addWidget(Theme::label(tr("Пока никто не заходил."), "muted"));
    for (const PlayerInfo &p : players) {
        auto *card = new QFrame;
        card->setObjectName("card");
        auto *l = new QHBoxLayout(card);
        l->setContentsMargins(14, 8, 14, 8);
        l->setSpacing(8);
        auto *texts = new QVBoxLayout;
        texts->setSpacing(2);
        texts->addWidget(Theme::label(p.name, "strong"));
        QStringList tags;
        if (p.online) tags << tr("в игре");
        if (p.op) tags << tr("админ");
        if (p.whitelisted) tags << tr("в белом списке");
        if (p.banned) tags << tr("забанен");
        auto *state = Theme::label(tags.isEmpty() ? tr("заходил раньше") : tags.join(", "), "muted");
        state->setWordWrap(true);
        if (p.online)
            state->setProperty("state", "on");
        texts->addWidget(state);
        l->addLayout(texts, 1);
        auto add = [&](const QString &text, const QString &cmd, const char *kind = nullptr) {
            auto *b = Theme::button(text, kind);
            b->setEnabled(running);
            connect(b, &QPushButton::clicked, this, [this, cmd] { command(cmd); });
            l->addWidget(b);
        };
        if (!p.banned) {
            add(p.op ? tr("Снять админа") : tr("Админ"), (p.op ? "deop " : "op ") + p.name);
            add(p.whitelisted ? tr("Из списка") : tr("В список"), (p.whitelisted ? "whitelist remove " : "whitelist add ") + p.name);
            if (p.online)
                add(tr("Кик"), "kick " + p.name);
        }
        add(p.banned ? tr("Разбанить") : tr("Бан"), (p.banned ? "pardon " : "ban ") + p.name, p.banned ? nullptr : "danger");
        m_rows->addWidget(card);
    }
}
