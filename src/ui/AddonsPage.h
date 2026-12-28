#pragma once
#include "core/Addons.h"
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QTimer;
class QVBoxLayout;

// Вкладка «Плагины» или «Моды»: каталог Modrinth и установленные файлы.
class AddonsPage : public QWidget {
    Q_OBJECT
public:
    explicit AddonsPage(const ServerInfo &server, QWidget *parent = nullptr);
    void setServer(const ServerInfo &server);
    void setRunning(bool running);
    void showInstalled();
    static QString tabTitle(Core core);

protected:
    void showEvent(QShowEvent *e) override;

private:
    void showCatalog();
    void search(bool more);
    void fillInstalled();
    void clearRows();
    QWidget *row(const QString &title, const QString &side, const QString &text, QPushButton *button);
    void note(const QString &text, bool warn);
    void done(const QStringList &names, const QString &error);

    ServerInfo m_server;
    Addons *m_addons;
    QLineEdit *m_query;
    QPushButton *m_catalogTab, *m_installedTab, *m_updateAll, *m_more;
    QLabel *m_note;
    QScrollArea *m_scroll;
    QVBoxLayout *m_rows;
    QTimer *m_typing;
    QList<QPushButton *> m_actions;
    int m_shown = 0;
    int m_request = 0;
    bool m_installedView = false;
    bool m_loaded = false;
    bool m_running = false;
};
