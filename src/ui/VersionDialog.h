#pragma once
#include "core/Installer.h"
#include <QDialog>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;

// Меняет версию игры у готового сервера.
class VersionDialog : public QDialog {
    Q_OBJECT
public:
    VersionDialog(const ServerInfo &server, VersionCatalog *catalog, QWidget *parent = nullptr);

signals:
    void done(const ServerInfo &server);

protected:
    void reject() override;

private:
    void load();
    void updateState();
    ServerInfo m_server;
    VersionCatalog *m_catalog;
    Installer *m_installer;
    QComboBox *m_version;
    QLabel *m_status;
    QProgressBar *m_progress;
    QPushButton *m_apply, *m_retry;
    bool m_busy = false;
};
