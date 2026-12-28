#include "SettingsPage.h"
#include "Theme.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QWheelEvent>
#include <algorithm>

namespace {
// Колесо мыши при прокрутке страницы не должно менять значения.
template <class W> struct NoWheel : W {
    using W::W;
    void wheelEvent(QWheelEvent *e) override { e->ignore(); }
};
}

SettingsPage::SettingsPage(const ServerInfo &server, QWidget *parent) : QWidget(parent), m_server(server)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 12, 0, 0);

    m_stack = new QStackedWidget;
    m_stack->addWidget(buildSimple());
    m_stack->addWidget(buildTable());
    root->addWidget(m_stack, 1);

    auto *bar = new QHBoxLayout;
    auto *mode = Theme::button(tr("Все параметры"));
    m_note = Theme::label({}, "muted");
    m_note->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_revert = Theme::button(tr("Отменить"));
    m_save = Theme::button(tr("Сохранить"), "primary");
    bar->addWidget(mode);
    bar->addWidget(m_note, 1);
    bar->addWidget(m_revert);
    bar->addWidget(m_save);
    root->addLayout(bar);

    connect(mode, &QPushButton::clicked, this, [this, mode] {
        const bool toTable = m_stack->currentIndex() == 0;
        m_stack->setCurrentIndex(toTable ? 1 : 0);
        mode->setText(toTable ? tr("Основные") : tr("Все параметры"));
        fill();
    });
    connect(m_save, &QPushButton::clicked, this, &SettingsPage::save);
    connect(m_revert, &QPushButton::clicked, this, &SettingsPage::reload);
    reload();
}

QWidget *SettingsPage::buildSimple()
{
    auto *inner = new QWidget;
    auto *f = m_form = new QFormLayout(inner);
    f->setContentsMargins(0, 4, 16, 12);
    f->setVerticalSpacing(10);
    f->setHorizontalSpacing(24);
    f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto heading = [f](const QString &t) {
        auto *l = Theme::label(t, "heading");
        l->setContentsMargins(0, 10, 0, 2);
        f->addRow(l);
    };

    heading(tr("Игра"));
    addText(f, "motd", tr("Описание в списке серверов"));
    addChoice(f, "gamemode", tr("Режим"),
              {{"survival", tr("Выживание")}, {"creative", tr("Творчество")},
               {"adventure", tr("Приключение")}, {"spectator", tr("Наблюдатель")}}, "survival");
    addChoice(f, "difficulty", tr("Сложность"),
              {{"peaceful", tr("Мирная")}, {"easy", tr("Лёгкая")}, {"normal", tr("Нормальная")}, {"hard", tr("Сложная")}}, "easy");
    addToggle(f, "hardcore", tr("Хардкор: после смерти только наблюдение"), false);
    if (m_server.usesGameRules()) {
        auto *pvp = new QCheckBox(tr("Игроки могут бить друг друга"));
        f->addRow(QString(), pvp);
        addHint(f, tr("В этой версии PvP хранится в самом мире. Программа поменяет его командой, когда сервер запустится."));
        pvp->setTristate(true);
        m_fillers << [this, pvp] {
            pvp->setCheckState(!m_server.pendingPvp ? Qt::PartiallyChecked
                               : *m_server.pendingPvp ? Qt::Checked : Qt::Unchecked);
        };
        connect(pvp, &QCheckBox::clicked, this, [this, pvp] {
            if (pvp->checkState() == Qt::PartiallyChecked)
                pvp->setCheckState(Qt::Checked);
            m_server.pendingPvp = pvp->isChecked();
            markDirty();
        });
    } else {
        addToggle(f, "pvp", tr("Игроки могут бить друг друга"), true);
        addToggle(f, "allow-nether", tr("Незер открыт"), true);
        addToggle(f, "enable-command-block", tr("Командные блоки"), false);
    }
    addToggle(f, "allow-flight", tr("Не выгонять за полёт"), false, tr("Нужно, если есть моды или плагины на полёт."));

    heading(tr("Игроки"));
    addNumber(f, "max-players", tr("Мест на сервере"), 1, 1000, 20);
    addToggle(f, "online-mode", tr("Пускать только с лицензией Minecraft"), true,
              tr("Без проверки любой может войти под чужим ником, даже под ником админа."));
    addToggle(f, "white-list", tr("Белый список"), false,
              tr("Зайти смогут только добавленные. Добавляй друзей на вкладке «Игроки»."));

    heading(tr("Мир"));
    addText(f, "level-seed", tr("Сид"), tr("Действует только на новый мир."));
    addNumber(f, "spawn-protection", tr("Защита спавна, блоков"), 0, 1000, 16, tr("Внутри неё строить могут только админы. 0 выключает."));

    heading(tr("Производительность"));
    auto *ram = new NoWheel<QSpinBox>;
    ram->setRange(512, std::max({1024, totalRamMb(), m_server.ramMb}));
    ram->setSingleStep(512);
    ram->setSuffix(tr(" МБ"));
    f->addRow(tr("Память"), ram);
    addHint(f, tr("На компьютере %1 МБ. Оставь хотя бы 2000 МБ системе и игре.").arg(totalRamMb()));
    m_fillers << [this, ram] { ram->setValue(m_server.ramMb); };
    connect(ram, &QSpinBox::valueChanged, this, [this](int v) {
        if (m_filling)
            return;
        m_server.ramMb = v;
        markDirty();
    });
    addNumber(f, "view-distance", tr("Дальность прорисовки, чанков"), 2, 32, 10, tr("Если сервер лагает, поставь 6–8."));
    addNumber(f, "simulation-distance", tr("Дальность симуляции, чанков"), 2, 32, 10);

    heading(tr("Сеть"));
    addNumber(f, "server-port", tr("Порт"), 1024, 65535, 25565, tr("Менять нужно, только если серверов несколько."));

    heading(tr("Сервер"));
    m_version = Theme::button(tr("Сменить версию"));
    connect(m_version, &QPushButton::clicked, this, &SettingsPage::versionRequested);
    f->addRow(QString("%1 %2").arg(coreTitle(m_server.core), m_server.version), m_version);
    m_delete = Theme::button(tr("Удалить сервер"), "danger");
    connect(m_delete, &QPushButton::clicked, this, &SettingsPage::deleteRequested);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 18, 0, 0);
    row->addWidget(m_delete);
    row->addStretch();
    f->addRow(row);

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(inner);
    return scroll;
}

QWidget *SettingsPage::buildTable()
{
    auto *w = new QWidget;
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 4, 0, 8);
    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(tr("Поиск параметра"));
    m_filter->setClearButtonEnabled(true);
    m_table = new QTableWidget(0, 2);
    m_table->setHorizontalHeaderLabels({tr("Параметр"), tr("Значение")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->verticalHeader()->hide();
    l->addWidget(m_filter);
    l->addWidget(m_table, 1);
    auto *hint = Theme::label(tr("Полный список сервер запишет сам после первого запуска."), "muted");
    l->addWidget(hint);
    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &t) {
        for (int r = 0; r < m_table->rowCount(); ++r)
            m_table->setRowHidden(r, !m_table->item(r, 0)->text().contains(t.trimmed(), Qt::CaseInsensitive));
    });
    connect(m_table, &QTableWidget::cellChanged, this, [this](int r, int c) {
        if (c == 1)
            change(m_table->item(r, 0)->text(), m_table->item(r, 1)->text());
    });
    return w;
}

void SettingsPage::addHint(QFormLayout *f, const QString &hint)
{
    if (hint.isEmpty())
        return;
    auto *l = Theme::label(hint, "muted");
    l->setWordWrap(true);
    l->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    f->addRow(QString(), l);
}

void SettingsPage::addText(QFormLayout *f, const QString &key, const QString &title, const QString &hint)
{
    auto *e = new QLineEdit;
    e->setObjectName(key);
    f->addRow(title, e);
    addHint(f, hint);
    m_fillers << [this, e, key] { e->setText(m_props.value(key)); };
    connect(e, &QLineEdit::textEdited, this, [this, key](const QString &t) { change(key, t); });
}

void SettingsPage::addNumber(QFormLayout *f, const QString &key, const QString &title, int min, int max, int def, const QString &hint)
{
    auto *s = new NoWheel<QSpinBox>;
    s->setRange(min, max);
    f->addRow(title, s);
    addHint(f, hint);
    m_fillers << [this, s, key, def] {
        bool ok = false;
        const int v = m_props.value(key).toInt(&ok);
        s->setValue(ok ? v : def);
    };
    connect(s, &QSpinBox::valueChanged, this, [this, key](int v) { change(key, QString::number(v)); });
}

void SettingsPage::addToggle(QFormLayout *f, const QString &key, const QString &title, bool def, const QString &hint)
{
    auto *c = new QCheckBox(title);
    f->addRow(QString(), c);
    addHint(f, hint);
    m_fillers << [this, c, key, def] { c->setChecked(m_props.value(key, def ? "true" : "false") == "true"); };
    connect(c, &QCheckBox::toggled, this, [this, key](bool on) { change(key, on ? "true" : "false"); });
}

void SettingsPage::addChoice(QFormLayout *f, const QString &key, const QString &title, const QList<Choice> &choices, const QString &def)
{
    auto *b = new NoWheel<QComboBox>;
    for (const Choice &c : choices)
        b->addItem(c.second, c.first);
    f->addRow(title, b);
    m_fillers << [this, b, key, def] {
        QString v = m_props.value(key, def);
        bool numeric = false;
        const int n = v.toInt(&numeric); // до 1.14 режим и сложность писались числом
        const int i = numeric ? n : b->findData(v);
        b->setCurrentIndex(i >= 0 && i < b->count() ? i : b->findData(def));
    };
    connect(b, &QComboBox::activated, this, [this, b, key](int i) {
        const bool old = QVersionNumber::fromString(m_server.version) < QVersionNumber(1, 14);
        change(key, old ? QString::number(i) : b->itemData(i).toString());
    });
}

void SettingsPage::change(const QString &key, const QString &value)
{
    if (m_filling)
        return;
    m_props.set(key, value);
    markDirty();
}

// В узком окне подписи встают над полями, иначе правый край обрезается.
void SettingsPage::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    m_form->setRowWrapPolicy(width() < 640 ? QFormLayout::WrapAllRows : QFormLayout::DontWrapRows);
}

void SettingsPage::markDirty()
{
    m_dirty = true;
    m_save->setEnabled(true);
    m_revert->setEnabled(true);
    m_note->setText(tr("Не сохранено"));
}

void SettingsPage::reloadIfClean()
{
    if (!m_dirty)
        reload();
}

void SettingsPage::reload()
{
    m_props = Properties::load(m_server.propertiesPath());
    if (auto s = ServerInfo::load(m_server.dir))
        m_server = *s;
    m_dirty = false;
    m_save->setEnabled(false);
    m_revert->setEnabled(false);
    m_note->clear();
    fill();
}

void SettingsPage::fill()
{
    m_filling = true;
    for (const auto &f : m_fillers)
        f();
    fillTable();
    m_filling = false;
}

void SettingsPage::fillTable()
{
    QStringList keys = m_props.keys();
    keys.sort();
    m_table->setRowCount(int(keys.size()));
    for (int r = 0; r < keys.size(); ++r) {
        auto *k = new QTableWidgetItem(keys[r]);
        k->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        m_table->setItem(r, 0, k);
        m_table->setItem(r, 1, new QTableWidgetItem(m_props.value(keys[r])));
        m_table->setRowHidden(r, !keys[r].contains(m_filter->text().trimmed(), Qt::CaseInsensitive));
    }
}

void SettingsPage::setRunning(bool running)
{
    m_running = running;
    for (QPushButton *b : {m_delete, m_version}) {
        b->setEnabled(!running);
        b->setToolTip(running ? tr("Сначала останови сервер") : QString());
    }
    if (!running && !m_dirty)
        reload();
}

bool SettingsPage::save()
{
    QString error;
    if (!m_props.save(m_server.propertiesPath(), &error) || !m_server.save(&error)) {
        QMessageBox::warning(this, tr("Не сохранилось"), tr("Не могу записать настройки: %1").arg(error));
        return false;
    }
    m_dirty = false;
    m_save->setEnabled(false);
    m_revert->setEnabled(false);
    m_note->setText(m_running ? tr("Сохранено. Заработает после перезапуска сервера") : tr("Сохранено"));
    emit serverChanged(m_server);
    return true;
}
