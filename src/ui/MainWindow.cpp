#include "MainWindow.h"
#include "CreateDialog.h"
#include "Language.h"
#include "ServerPage.h"
#include "SettingsPage.h"
#include "Theme.h"
#include "VersionDialog.h"
#include "core/Addons.h"
#include "core/Playit.h"
#include "core/VersionCatalog.h"
#include <QCloseEvent>
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent), m_playit(new Playit(this)), m_catalog(new VersionCatalog(this))
{
    setWindowTitle("LinuxCraft");
    resize(1040, 700);
    setMinimumSize(820, 540);
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *side = new QWidget;
    side->setObjectName("sidebar");
    side->setAttribute(Qt::WA_StyledBackground);
    side->setFixedWidth(230);
    auto *sl = new QVBoxLayout(side);
    sl->setContentsMargins(12, 16, 12, 12);
    sl->setSpacing(12);
    auto *brand = new QHBoxLayout;
    auto *logo = new QLabel;
    logo->setPixmap(windowIcon().isNull() ? QPixmap(":/48x48/linuxcraft.png")
                                          : windowIcon().pixmap(QSize(40, 40), devicePixelRatioF()));
    brand->addWidget(logo);
    brand->addWidget(Theme::label("LinuxCraft", "heading"), 1);
    sl->addLayout(brand);
    m_list = new QListWidget;
    sl->addWidget(m_list, 1);
    auto *add = Theme::button(tr("Новый сервер"));
    sl->addWidget(add);
    auto *language = new QComboBox;
    language->setObjectName("language");
    language->addItem("Русский", "ru");
    language->addItem("English", "en");
    language->setCurrentIndex(language->findData(Language::current()));
    sl->addWidget(language);
    connect(language, &QComboBox::activated, this, [this, language] {
        const QString code = language->currentData().toString();
        if (code == Language::current())
            return;
        for (ServerPage *p : pages())
            if (p->isRunning() || p->settings()->isDirty()) {
                QMessageBox::information(this, "LinuxCraft", tr("Останови серверы и сохрани настройки, тогда язык можно будет сменить."));
                language->setCurrentIndex(language->findData(Language::current()));
                return;
            }
        Language::choose(code);
        emit languageChanged();
    });
    root->addWidget(side);

    m_stack = new QStackedWidget;
    auto *empty = new QWidget;
    auto *el = new QVBoxLayout(empty);
    el->setAlignment(Qt::AlignCenter);
    el->setSpacing(12);
    auto *art = new QLabel;
    art->setPixmap(QPixmap(":/256x256/linuxcraft.png").scaled(180, 180, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    auto *first = Theme::button(tr("Создать сервер"), "primary");
    el->addWidget(art, 0, Qt::AlignCenter);
    el->addWidget(Theme::label(tr("Серверов пока нет"), "title"), 0, Qt::AlignCenter);
    el->addWidget(Theme::label(tr("Выбери версию, остальное программа скачает и настроит сама."), "muted"), 0, Qt::AlignCenter);
    el->addWidget(first, 0, Qt::AlignCenter);
    m_stack->addWidget(empty);
    root->addWidget(m_stack, 1);

    connect(add, &QPushButton::clicked, this, &MainWindow::openCreate);
    connect(first, &QPushButton::clicked, this, &MainWindow::openCreate);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) { m_stack->setCurrentIndex(row + 1); });
    // Аккаунт привязали при работающем сервере: сразу открываем доступ.
    connect(m_playit, &Playit::linked, this, [this] {
        ServerPage *target = nullptr;
        if (current() && current()->isRunning())
            target = current();
        for (ServerPage *p : pages())
            if (!target && p->isRunning())
                target = p;
        if (target && target->server().share)
            QMetaObject::invokeMethod(this, [this, target] { giveTunnel(target); }, Qt::QueuedConnection);
    });
    for (const ServerInfo &s : ServerStore::list())
        addServer(s, false);
    m_list->setCurrentRow(m_list->count() ? 0 : -1);
}

QList<ServerPage *> MainWindow::pages() const
{
    QList<ServerPage *> out;
    for (int i = 1; i < m_stack->count(); ++i)
        out << static_cast<ServerPage *>(m_stack->widget(i));
    return out;
}

ServerPage *MainWindow::current() const { return qobject_cast<ServerPage *>(m_stack->currentWidget()); }

void MainWindow::addServer(const ServerInfo &server, bool select)
{
    m_stack->addWidget(makePage(server));
    m_list->addItem(server.name);
    if (select)
        m_list->setCurrentRow(m_list->count() - 1);
    refreshList();
}

ServerPage *MainWindow::makePage(const ServerInfo &server)
{
    auto *page = new ServerPage(server, m_playit);
    connect(page, &ServerPage::tunnelRequested, this, &MainWindow::giveTunnel);
    connect(page, &ServerPage::tunnelReleased, this, &MainWindow::releaseTunnel);
    connect(page, &ServerPage::deleteRequested, this, &MainWindow::remove);
    connect(page, &ServerPage::versionRequested, this, &MainWindow::changeVersion);
    connect(page, &ServerPage::stateChanged, this, [this] {
        refreshList();
        if (!m_quitting)
            return;
        for (ServerPage *p : pages())
            if (p->isRunning())
                return;
        QMetaObject::invokeMethod(this, &QWidget::close, Qt::QueuedConnection);
    });
    return page;
}

void MainWindow::changeVersion(ServerPage *page)
{
    if (page->isRunning())
        return;
    auto *d = new VersionDialog(page->server(), m_catalog, this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    connect(d, &VersionDialog::done, page, [this, page](const ServerInfo &s) {
        const bool versionChanged = s.version != page->server().version;
        // Набор настроек зависит от версии, поэтому страница собирается заново.
        ServerPage *fresh = makePage(s);
        const int i = m_stack->indexOf(page);
        const bool shown = m_stack->currentWidget() == page;
        m_stack->insertWidget(i, fresh);
        m_stack->removeWidget(page);
        page->deleteLater();
        if (shown)
            m_stack->setCurrentWidget(fresh);
        refreshList();
        if (versionChanged && !Addons(s).installed().isEmpty())
            fresh->openAddons(); // дополнения под старую версию нужно обновить
    });
    d->open(); // окно модальное: запустить сервер во время замены нельзя
}

void MainWindow::refreshList()
{
    const auto all = pages();
    for (int i = 0; i < all.size() && i < m_list->count(); ++i) {
        const auto s = all[i]->process()->state();
        const QString mark = s == ServerProcess::State::Stopped ? "" : s == ServerProcess::State::Running ? tr("  (работает)") : tr("  (ждём)");
        m_list->item(i)->setText(all[i]->server().name + mark);
        m_list->item(i)->setForeground(s == ServerProcess::State::Running ? QColor("#9ad05f") : QColor("#f1e9dc"));
    }
}

void MainWindow::openCreate()
{
    auto *d = new CreateDialog(m_catalog, this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    connect(d, &CreateDialog::created, this, [this](const ServerInfo &s) { addServer(s, true); });
    d->open();
}

void MainWindow::giveTunnel(ServerPage *page)
{
    if (!m_playit->isLinked() || !page->isRunning())
        return;
    if (m_owner && m_owner != page)
        m_owner->setTunnelOwner(false);
    m_owner = page;
    page->setTunnelOwner(true);
    m_playit->open(page->process()->port());
}

void MainWindow::releaseTunnel(ServerPage *page)
{
    if (m_owner != page)
        return;
    m_owner = nullptr;
    m_playit->close();
    page->setTunnelOwner(false);
}

void MainWindow::remove(ServerPage *page)
{
    if (page->isRunning())
        return;
    QMessageBox box(QMessageBox::Question, tr("Удалить сервер?"),
                    tr("Сервер «%1» вместе с миром переместится в корзину.").arg(page->server().name),
                    QMessageBox::Cancel, this);
    box.setTextFormat(Qt::PlainText);
    auto *yes = box.addButton(tr("В корзину"), QMessageBox::DestructiveRole);
    box.exec();
    if (box.clickedButton() != yes)
        return;
    if (!QFile::moveToTrash(page->server().dir)) {
        QMessageBox::warning(this, tr("Не удалилось"),
                             tr("Корзина недоступна. Папку сервера можно удалить вручную: %1").arg(page->server().dir));
        return;
    }
    const int i = m_stack->indexOf(page);
    m_stack->removeWidget(page);
    delete m_list->takeItem(i - 1);
    page->deleteLater();
    m_stack->setCurrentIndex(m_list->currentRow() + 1);
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    bool running = false, dirty = false;
    for (ServerPage *p : pages()) {
        running |= p->isRunning();
        dirty |= p->settings()->isDirty();
    }
    if (m_quitting) {
        running ? e->ignore() : e->accept();
        return;
    }
    if (dirty && QMessageBox::question(this, tr("Выйти без сохранения?"), tr("Есть несохранённые настройки. Они пропадут."))
                     != QMessageBox::Yes)
        return e->ignore();
    if (!running)
        return e->accept();
    e->ignore();
    if (QMessageBox::question(this, tr("Сервер работает"), tr("Сохранить мир, остановить сервер и выйти?")) != QMessageBox::Yes)
        return;
    m_quitting = true;
    for (ServerPage *p : pages())
        p->process()->stop();
}
