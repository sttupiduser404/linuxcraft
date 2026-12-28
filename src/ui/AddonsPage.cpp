#include "AddonsPage.h"
#include "Theme.h"
#include <QDesktopServices>
#include <QDir>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QUrl>

AddonsPage::AddonsPage(const ServerInfo &server, QWidget *parent)
    : QWidget(parent), m_server(server), m_addons(new Addons(server, this)), m_typing(new QTimer(this))
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 12, 0, 0);
    root->setSpacing(10);

    auto *top = new QHBoxLayout;
    m_catalogTab = Theme::button(tr("Каталог"));
    m_installedTab = Theme::button({});
    for (QPushButton *b : {m_catalogTab, m_installedTab})
        b->setCheckable(true);
    m_updateAll = Theme::button(tr("Обновить все"));
    auto *folder = Theme::button(tr("Открыть папку"));
    top->addWidget(m_catalogTab);
    top->addWidget(m_installedTab);
    top->addStretch();
    top->addWidget(folder);
    root->addLayout(top);

    m_query = new QLineEdit;
    m_query->setPlaceholderText(tr("Поиск на Modrinth"));
    m_query->setClearButtonEnabled(true);
    root->addWidget(m_query);
    m_note = Theme::label({}, "muted");
    m_note->setWordWrap(true);
    auto *info = new QHBoxLayout;
    info->addWidget(m_note, 1);
    info->addStretch(0);
    info->addWidget(m_updateAll, 0, Qt::AlignTop);
    root->addLayout(info);

    auto *inner = new QWidget;
    auto *il = new QVBoxLayout(inner);
    il->setContentsMargins(0, 0, 12, 0);
    m_rows = new QVBoxLayout;
    m_rows->setSpacing(8);
    il->addLayout(m_rows);
    m_more = Theme::button(tr("Показать ещё"));
    il->addWidget(m_more, 0, Qt::AlignLeft);
    il->addStretch();
    m_scroll = new QScrollArea;
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setWidget(inner);
    root->addWidget(m_scroll, 1);

    m_typing->setSingleShot(true);
    m_typing->setInterval(350);
    connect(m_typing, &QTimer::timeout, this, [this] { search(false); });
    connect(m_query, &QLineEdit::textEdited, m_typing, qOverload<>(&QTimer::start));
    connect(m_query, &QLineEdit::returnPressed, this, [this] { search(false); });
    connect(m_more, &QPushButton::clicked, this, [this] { search(true); });
    connect(m_catalogTab, &QPushButton::clicked, this, &AddonsPage::showCatalog);
    connect(m_installedTab, &QPushButton::clicked, this, &AddonsPage::showInstalled);
    connect(folder, &QPushButton::clicked, this, [this] {
        QDir().mkpath(m_server.addonsDir());
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_server.addonsDir()));
    });
    connect(m_updateAll, &QPushButton::clicked, this, [this] {
        for (QPushButton *b : std::as_const(m_actions))
            b->setEnabled(false);
        m_updateAll->setEnabled(false);
        m_addons->updateAll([this](const QStringList &names, const QString &error) {
            done(names, error);
            if (error.isEmpty() && names.isEmpty())
                note(tr("Новых версий нет"), false);
        });
    });
    connect(m_addons, &Addons::progress, this, [this](const QString &t) { note(t, false); });
    connect(m_addons, &Addons::changed, this, [this] {
        if (m_installedView)
            fillInstalled();
        else
            m_installedTab->setText(tr("Установлено: %1").arg(m_addons->installed().size()));
    });
    m_catalogTab->setChecked(true);
    m_updateAll->hide();
    m_more->hide();
    m_installedTab->setText(tr("Установлено: %1").arg(m_addons->installed().size()));
}

QString AddonsPage::tabTitle(Core core) { return core == Core::Paper ? tr("Плагины") : tr("Моды"); }

void AddonsPage::setServer(const ServerInfo &server)
{
    m_server = server;
    m_addons->setServer(server);
}

void AddonsPage::setRunning(bool running)
{
    m_running = running;
    if (m_installedView)
        fillInstalled();
}

void AddonsPage::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (m_installedView)
        fillInstalled(); // файлы могли положить вручную
    else if (!m_loaded)
        search(false);
}

void AddonsPage::note(const QString &text, bool warn)
{
    Theme::restyle(m_note, "role", warn ? "warn" : "muted");
    m_note->setText(text);
    m_note->setVisible(!text.isEmpty());
}

void AddonsPage::clearRows()
{
    m_actions.clear();
    while (QLayoutItem *item = m_rows->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

QWidget *AddonsPage::row(const QString &title, const QString &side, const QString &text, QPushButton *button)
{
    auto *card = new QFrame;
    card->setObjectName("card");
    auto *l = new QHBoxLayout(card);
    l->setContentsMargins(14, 10, 14, 10);
    l->setSpacing(14);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(3);
    // Тексты из каталога чужие: показываем как обычный текст, без разметки.
    auto *t = Theme::label(title, "strong");
    auto *d = Theme::label(text, "muted");
    auto *s = Theme::label(side, "muted");
    for (QLabel *x : {t, d, s}) {
        x->setTextFormat(Qt::PlainText);
        x->setWordWrap(true);
    }
    texts->addWidget(t);
    texts->addWidget(d);
    if (!side.isEmpty())
        texts->addWidget(s);
    else
        delete s;
    l->addLayout(texts, 1);
    if (button) {
        m_actions << button;
        l->addWidget(button, 0, Qt::AlignVCenter);
    }
    return card;
}

void AddonsPage::showCatalog()
{
    m_installedView = false;
    m_catalogTab->setChecked(true);
    m_installedTab->setChecked(false);
    m_query->show();
    m_updateAll->hide();
    search(false);
}

void AddonsPage::showInstalled()
{
    m_installedView = true;
    ++m_request;
    m_catalogTab->setChecked(false);
    m_installedTab->setChecked(true);
    m_query->hide();
    m_more->hide();
    fillInstalled();
}

void AddonsPage::search(bool more)
{
    if (m_installedView)
        return;
    m_typing->stop();
    m_loaded = true;
    if (!more)
        m_shown = 0;
    m_more->setEnabled(false);
    if (!more)
        note(tr("Ищу…"), false);
    const int request = ++m_request;
    m_addons->search(m_query->text(), m_shown, [this, request, more](const QList<CatalogAddon> &found, int total, const QString &error) {
        if (request != m_request)
            return;
        if (!more) {
            clearRows();
            m_scroll->verticalScrollBar()->setValue(0);
        }
        m_more->setEnabled(true);
        if (!error.isEmpty()) {
            m_loaded = false; // при следующем открытии вкладки попробуем снова
            m_more->setVisible(more);
            return note(error, true);
        }
        QSet<QString> have;
        for (const InstalledAddon &a : m_addons->installed())
            have.insert(a.projectId);
        for (const CatalogAddon &a : found) {
            const bool installed = have.contains(a.projectId);
            auto *b = Theme::button(installed ? tr("Установлено") : tr("Установить"));
            b->setEnabled(!installed && !m_addons->busy());
            b->setProperty("installed", installed);
            connect(b, &QPushButton::clicked, this, [this, b, id = a.projectId] {
                for (QPushButton *x : std::as_const(m_actions))
                    x->setEnabled(false);
                b->setText(tr("Ставлю…"));
                QPointer<QPushButton> guard(b);
                m_addons->install(id, [this, guard](const QStringList &names, const QString &error) {
                    if (guard) {
                        guard->setText(error.isEmpty() ? tr("Установлено") : tr("Установить"));
                        guard->setProperty("installed", error.isEmpty());
                    }
                    done(names, error);
                });
            });
            m_rows->addWidget(row(a.title, tr("%1 · скачали %2").arg(a.author, QLocale().toString(a.downloads)), a.description, b));
        }
        m_shown += int(found.size());
        m_more->setVisible(m_shown < total && !found.isEmpty());
        if (total == 0)
            note(tr("Для %1 %2 ничего не нашлось").arg(coreTitle(m_server.core), m_server.version), false);
        else
            note(tr("Подходит для %1 %2: %3. Ставь только то, чему доверяешь: дополнения работают с правами твоего пользователя.")
                     .arg(coreTitle(m_server.core), m_server.version, QLocale().toString(total)), false);
    });
}

void AddonsPage::fillInstalled()
{
    const QList<InstalledAddon> list = m_addons->installed();
    m_installedTab->setText(tr("Установлено: %1").arg(list.size()));
    clearRows();
    bool stale = false, managed = false;
    for (const InstalledAddon &a : list) {
        const bool other = !a.gameVersion.isEmpty() && a.gameVersion != m_server.version;
        stale |= other;
        managed |= !a.projectId.isEmpty();
        auto *b = Theme::button(tr("Удалить"), "danger");
        b->setEnabled(!m_running && !m_addons->busy());
        b->setToolTip(m_running ? tr("Сначала останови сервер") : QString());
        connect(b, &QPushButton::clicked, this, [this, a] {
            // Строка с этой кнопкой удалится вместе со списком, поэтому действуем после обработки нажатия.
            QTimer::singleShot(0, this, [this, a] {
                QString error;
                if (m_addons->remove(a, &error))
                    note(tr("%1 удалён").arg(a.title), false);
                else
                    note(error, true);
            });
        });
        const QString text = a.projectId.isEmpty() ? tr("Файл добавлен вручную: %1").arg(a.file)
                             : other ? tr("Версия %1 поставлена для %2").arg(a.versionNumber, a.gameVersion)
                                     : tr("Версия %1").arg(a.versionNumber);
        m_rows->addWidget(row(a.title, {}, text, b));
    }
    m_updateAll->setVisible(managed);
    m_updateAll->setEnabled(!m_running && !m_addons->busy());
    m_updateAll->setToolTip(m_running ? tr("Сначала останови сервер") : QString());
    if (list.isEmpty())
        note(tr("Пока пусто. Найди что-нибудь в каталоге или положи .jar в папку."), false);
    else if (stale)
        note(tr("Часть поставлена для другой версии игры и может не запуститься. Нажми «Обновить все», а что не обновится, удали."), true);
    else
        note({}, false);
}

void AddonsPage::done(const QStringList &names, const QString &error)
{
    if (m_installedView) {
        fillInstalled();
    } else {
        for (QPushButton *b : std::as_const(m_actions))
            b->setEnabled(!b->property("installed").toBool());
    }
    if (!error.isEmpty())
        note(error, true);
    else if (!names.isEmpty())
        note(m_running ? tr("Готово: %1. Заработает после перезапуска сервера").arg(names.join(", "))
                       : tr("Готово: %1").arg(names.join(", ")), false);
}
