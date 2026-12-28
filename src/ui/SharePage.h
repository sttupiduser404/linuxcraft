#pragma once
#include "core/ServerStore.h"
#include <QWidget>

class Playit;
class QCheckBox;
class QLabel;
class QPushButton;

// Вкладка «Друзья»: адрес сервера и привязка аккаунта playit.gg.
class SharePage : public QWidget {
    Q_OBJECT
public:
    SharePage(const ServerInfo &server, Playit *playit, QWidget *parent = nullptr);
    void setServer(const ServerInfo &server) { m_server = server; refresh(); }
    // owner: туннель сейчас ведёт на этот сервер
    void setRuntime(bool running, bool owner, int port);

signals:
    void shareToggled(bool on);
    void openTunnelRequested();

private:
    void refresh();
    void link();
    ServerInfo m_server;
    Playit *m_playit;
    QLabel *m_title, *m_text, *m_address, *m_local;
    QPushButton *m_action, *m_copy, *m_unlink;
    QCheckBox *m_share;
    bool m_running = false;
    bool m_owner = false;
    int m_port = 25565;
};
