#pragma once
#include "core/Players.h"
#include "core/ServerStore.h"
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;
class QVBoxLayout;
class ServerProcess;

// Вкладка «Игроки»: админы, белый список, баны. Меняет их командами работающего сервера.
class PlayersPage : public QWidget {
    Q_OBJECT
public:
    PlayersPage(const ServerInfo &server, ServerProcess *process, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *e) override;

private:
    void refresh();
    void command(const QString &text);
    void rebuild(const QList<PlayerInfo> &players, bool running);

    ServerInfo m_server;
    ServerProcess *m_process;
    QLineEdit *m_name;
    QPushButton *m_allow, *m_op, *m_whitelist;
    QLabel *m_note;
    QVBoxLayout *m_rows;
    QTimer *m_timer;
    QList<PlayerInfo> m_players;
    bool m_running = false;
    bool m_built = false;
};
