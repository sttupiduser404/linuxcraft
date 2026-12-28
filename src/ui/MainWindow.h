#pragma once
#include "core/ServerStore.h"
#include <QWidget>

class Playit;
class QListWidget;
class QStackedWidget;
class ServerPage;
class VersionCatalog;

class MainWindow : public QWidget {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    Playit *playit() const { return m_playit; }
    ServerPage *current() const;
    void addServer(const ServerInfo &server, bool select);

signals:
    void languageChanged();

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    QList<ServerPage *> pages() const;
    void openCreate();
    void giveTunnel(ServerPage *page);
    void releaseTunnel(ServerPage *page);
    void remove(ServerPage *page);
    void changeVersion(ServerPage *page);
    ServerPage *makePage(const ServerInfo &server);
    void refreshList();
    Playit *m_playit;
    VersionCatalog *m_catalog;
    QListWidget *m_list;
    QStackedWidget *m_stack;
    ServerPage *m_owner = nullptr;
    bool m_quitting = false;
};
