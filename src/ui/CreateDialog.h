#pragma once
#include "core/Installer.h"
#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;

class CreateDialog : public QDialog {
    Q_OBJECT
public:
    explicit CreateDialog(VersionCatalog *catalog, QWidget *parent = nullptr);

signals:
    void created(const ServerInfo &server);

protected:
    void reject() override;

private:
    void loadVersions();
    void updateState();
    void submit();
    VersionCatalog *m_catalog;
    Installer *m_installer;
    QLineEdit *m_name;
    QComboBox *m_core, *m_version;
    QLabel *m_coreHint, *m_status;
    QSpinBox *m_ram;
    QCheckBox *m_online, *m_eula;
    QProgressBar *m_progress;
    QPushButton *m_create, *m_retry;
    QWidget *m_form;
    int m_request = 0;
    bool m_busy = false;
};
