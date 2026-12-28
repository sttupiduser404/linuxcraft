#include "CreateDialog.h"
#include "Theme.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <algorithm>

CreateDialog::CreateDialog(VersionCatalog *catalog, QWidget *parent)
    : QDialog(parent), m_catalog(catalog), m_installer(new Installer(catalog, this))
{
    setWindowTitle(tr("Новый сервер"));
    setMinimumWidth(520);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 24, 24, 24);
    root->setSpacing(14);
    root->addWidget(Theme::label(tr("Новый сервер"), "title"));

    m_form = new QWidget;
    auto *form = new QFormLayout(m_form);
    form->setContentsMargins(0, 0, 0, 0);
    form->setVerticalSpacing(12);
    form->setHorizontalSpacing(16);

    m_name = new QLineEdit(tr("Мой сервер"));
    m_name->setMaxLength(48);
    form->addRow(tr("Название"), m_name);

    m_core = new QComboBox;
    m_core->addItem(tr("Paper: быстрый, с плагинами"), int(Core::Paper));
    m_core->addItem(tr("Vanilla: как в обычной игре"), int(Core::Vanilla));
    m_core->addItem(tr("Fabric: с модами"), int(Core::Fabric));
    m_core->addItem(tr("Forge: с модами"), int(Core::Forge));
    m_core->addItem(tr("NeoForge: с модами"), int(Core::NeoForge));
    form->addRow(tr("Тип"), m_core);
    m_coreHint = Theme::label({}, "muted");
    m_coreHint->setWordWrap(true);
    form->addRow(QString(), m_coreHint);

    m_version = new QComboBox;
    m_version->setMaxVisibleItems(16);
    form->addRow(tr("Версия"), m_version);

    m_ram = new QSpinBox;
    m_ram->setRange(512, std::max(1024, totalRamMb()));
    m_ram->setSingleStep(512);
    m_ram->setSuffix(tr(" МБ"));
    m_ram->setValue(recommendedRamMb());
    form->addRow(tr("Память"), m_ram);

    m_online = new QCheckBox(tr("Пускать только с лицензией Minecraft"));
    m_online->setChecked(true);
    form->addRow(QString(), m_online);
    auto *onlineWarn = Theme::label(tr("Без проверки любой может войти под чужим ником, даже под ником админа. "
                                       "Включи белый список и ставь плагин с паролями."), "warn");
    onlineWarn->setWordWrap(true);
    onlineWarn->hide();
    form->addRow(QString(), onlineWarn);
    connect(m_online, &QCheckBox::toggled, onlineWarn, &QWidget::setHidden);

    m_eula = new QCheckBox(tr("Я принимаю лицензию Minecraft"));
    auto *eulaLink = new QLabel(QString("<a href=\"https://aka.ms/MinecraftEULA\">%1</a>").arg(tr("Прочитать лицензию (EULA)")));
    eulaLink->setOpenExternalLinks(true);
    form->addRow(QString(), m_eula);
    form->addRow(QString(), eulaLink);
    root->addWidget(m_form);

    m_status = new QLabel;
    m_status->setWordWrap(true);
    root->addWidget(m_status);
    m_progress = new QProgressBar;
    m_progress->hide();
    root->addWidget(m_progress);
    root->addStretch();

    auto *buttons = new QHBoxLayout;
    m_retry = Theme::button(tr("Обновить список версий"));
    m_retry->hide();
    auto *cancel = Theme::button(tr("Отмена"));
    m_create = Theme::button(tr("Создать"), "primary");
    m_create->setDefault(true);
    buttons->addWidget(m_retry);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(m_create);
    root->addLayout(buttons);

    connect(cancel, &QPushButton::clicked, this, &CreateDialog::reject);
    connect(m_create, &QPushButton::clicked, this, &CreateDialog::submit);
    connect(m_retry, &QPushButton::clicked, this, &CreateDialog::loadVersions);
    connect(m_core, &QComboBox::currentIndexChanged, this, &CreateDialog::loadVersions);
    connect(m_name, &QLineEdit::textChanged, this, &CreateDialog::updateState);
    connect(m_eula, &QCheckBox::toggled, this, &CreateDialog::updateState);

    connect(m_installer, &Installer::progress, this, [this](const QString &stage, qint64 done, qint64 total) {
        const QLocale l;
        m_status->setText(total > 0 ? tr("%1: %2 из %3").arg(stage, l.formattedDataSize(done), l.formattedDataSize(total)) : stage);
        m_progress->setRange(0, total > 0 ? 100 : 0);
        if (total > 0)
            m_progress->setValue(int(done * 100 / total));
    });
    connect(m_installer, &Installer::failed, this, [this](const QString &error) {
        m_busy = false;
        m_progress->hide();
        m_status->setText(error);
        Theme::restyle(m_status, "role", "warn");
        updateState();
    });
    connect(m_installer, &Installer::finished, this, [this](const ServerInfo &s) {
        m_busy = false;
        emit created(s);
        accept();
    });
    loadVersions();
}

void CreateDialog::loadVersions()
{
    const auto core = Core(m_core->currentData().toInt());
    m_coreHint->setText(core == Core::Paper    ? tr("Подходит почти всем. Друзья заходят с обычной игры, плагины ставятся прямо из программы.")
                        : core == Core::Vanilla
                              ? tr("Официальный сервер Mojang без изменений.")
                              : tr("Моды ставятся прямо из программы. Друзьям нужен тот же %1 и большинство тех же модов.").arg(coreTitle(core)));
    m_version->clear();
    m_version->setPlaceholderText(tr("Загружаю список…"));
    m_retry->hide();
    m_status->clear();
    const int request = ++m_request;
    QPointer<CreateDialog> self(this);
    m_catalog->versions(core, [this, self, request](const QStringList &versions, const QString &error) {
        if (!self || request != m_request)
            return;
        m_version->clear();
        m_version->addItems(versions);
        m_version->setPlaceholderText(tr("Список не загрузился"));
        m_retry->setVisible(!error.isEmpty());
        m_status->setText(error);
        Theme::restyle(m_status, "role", "warn");
        if (!versions.isEmpty())
            m_version->setCurrentIndex(0);
        updateState();
    });
    updateState();
}

void CreateDialog::updateState()
{
    m_form->setEnabled(!m_busy);
    m_create->setEnabled(!m_busy && m_eula->isChecked() && m_version->currentIndex() >= 0
                         && !m_name->text().trimmed().isEmpty());
    m_create->setToolTip(m_eula->isChecked() ? QString() : tr("Сначала прими лицензию"));
}

void CreateDialog::submit()
{
    ServerInfo s;
    s.name = m_name->text().trimmed();
    s.core = Core(m_core->currentData().toInt());
    s.version = m_version->currentText();
    s.ramMb = m_ram->value();
    Properties p;
    p.set("motd", s.name);
    p.set("online-mode", m_online->isChecked() ? "true" : "false");
    p.set("server-port", "25565");
    m_busy = true;
    Theme::restyle(m_status, "role", "muted");
    m_progress->show();
    updateState();
    m_installer->create(s, p);
}

void CreateDialog::reject()
{
    if (m_busy)
        m_installer->cancel();
    m_busy = false;
    QDialog::reject();
}
