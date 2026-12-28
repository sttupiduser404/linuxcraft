#pragma once
#include "core/ServerProcess.h"
#include <QWidget>

class Playit;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class SettingsPage;
class AddonsPage;
class SharePage;

class ServerPage : public QWidget {
    Q_OBJECT
public:
    ServerPage(const ServerInfo &server, Playit *playit, QWidget *parent = nullptr);
    const ServerInfo &server() const { return m_server; }
    ServerProcess *process() const { return m_process; }
    SettingsPage *settings() const { return m_settings; }
    QTabWidget *tabs() const { return m_tabs; }
    AddonsPage *addons() const { return m_addons; } // nullptr у Vanilla
    void openAddons();
    void setTunnelOwner(bool owner);
    bool isRunning() const { return m_process->state() != ServerProcess::State::Stopped; }

signals:
    void stateChanged();
    void tunnelRequested(ServerPage *page);
    void tunnelReleased(ServerPage *page);
    void deleteRequested(ServerPage *page);
    void versionRequested(ServerPage *page);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void toggle();
    void onState(ServerProcess::State s);
    void updateHeader();
    void showProblem(const QString &text);

    ServerInfo m_server;
    Playit *m_playit;
    ServerProcess *m_process;
    QLabel *m_status, *m_details, *m_problem;
    QPushButton *m_power;
    QTabWidget *m_tabs;
    QPlainTextEdit *m_console;
    QLineEdit *m_input;
    SettingsPage *m_settings;
    SharePage *m_share;
    AddonsPage *m_addons = nullptr;
    QStringList m_history;
    int m_historyPos = 0;
    bool m_owner = false;
};
