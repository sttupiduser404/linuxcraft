#pragma once
#include "core/Properties.h"
#include "core/ServerStore.h"
#include <QWidget>
#include <functional>

class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTableWidget;

// Редактор server.properties: понятные поля и таблица со всеми параметрами.
class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(const ServerInfo &server, QWidget *parent = nullptr);
    void reloadIfClean();
    bool isDirty() const { return m_dirty; }
    void setRunning(bool running);
    bool save();
    void updateServer(const ServerInfo &server) { m_server = server; }

protected:
    void resizeEvent(QResizeEvent *e) override;

signals:
    void serverChanged(const ServerInfo &server);
    void deleteRequested();
    void versionRequested();

private:
    using Choice = std::pair<QString, QString>; // значение, подпись
    QWidget *buildSimple();
    QWidget *buildTable();
    void addText(QFormLayout *f, const QString &key, const QString &title, const QString &hint = {});
    void addNumber(QFormLayout *f, const QString &key, const QString &title, int min, int max, int def, const QString &hint = {});
    void addToggle(QFormLayout *f, const QString &key, const QString &title, bool def, const QString &hint = {});
    void addChoice(QFormLayout *f, const QString &key, const QString &title, const QList<Choice> &choices, const QString &def);
    void addHint(QFormLayout *f, const QString &hint);
    void change(const QString &key, const QString &value);
    void markDirty();
    void reload();
    void fill();
    void fillTable();

    ServerInfo m_server;
    Properties m_props;
    QList<std::function<void()>> m_fillers;
    QStackedWidget *m_stack;
    QFormLayout *m_form;
    QTableWidget *m_table;
    QLineEdit *m_filter;
    QLabel *m_note;
    QPushButton *m_save, *m_revert, *m_delete, *m_version;
    bool m_dirty = false;
    bool m_filling = false;
    bool m_running = false;
};
