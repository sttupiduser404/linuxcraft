#include "VersionDialog.h"
#include "Theme.h"
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>

VersionDialog::VersionDialog(const ServerInfo &server, VersionCatalog *catalog, QWidget *parent)
    : QDialog(parent), m_server(server), m_catalog(catalog), m_installer(new Installer(catalog, this))
{
    setWindowTitle(tr("Версия сервера"));
    setMinimumWidth(480);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 24, 24, 24);
    root->setSpacing(14);
    root->addWidget(Theme::label(tr("Версия сервера"), "title"));
    root->addWidget(Theme::label(tr("Сейчас: %1 %2").arg(coreTitle(server.core), server.version)
                                 + (server.build.isEmpty() ? QString() : tr(", сборка %1").arg(server.build)), "muted"));
    m_version = new QComboBox;
    m_version->setMaxVisibleItems(16);
    root->addWidget(m_version);
    auto *hint = Theme::label(server.worldDirs().isEmpty()
        ? tr("Мира ещё нет, можно выбрать любую версию.")
        : tr("Мир сохранится, а его копия ляжет в папку backups. Вернуться на старую версию с тем же миром нельзя, "
             "поэтому старых версий в списке нет."), "muted");
    hint->setWordWrap(true);
    root->addWidget(hint);
    m_status = Theme::label({}, "muted");
    m_status->setWordWrap(true);
    root->addWidget(m_status);
    m_progress = new QProgressBar;
    m_progress->hide();
    root->addWidget(m_progress);
    root->addStretch();
    auto *buttons = new QHBoxLayout;
    m_retry = Theme::button(tr("Обновить список версий"));
    auto *cancel = Theme::button(tr("Отмена"));
    m_apply = Theme::button({}, "primary");
    m_apply->setDefault(true);
    buttons->addWidget(m_retry);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(m_apply);
    root->addLayout(buttons);

    connect(cancel, &QPushButton::clicked, this, &VersionDialog::reject);
    connect(m_retry, &QPushButton::clicked, this, &VersionDialog::load);
    connect(m_version, &QComboBox::currentIndexChanged, this, &VersionDialog::updateState);
    connect(m_apply, &QPushButton::clicked, this, [this] {
        m_busy = true;
        Theme::restyle(m_status, "role", "muted");
        m_progress->show();
        updateState();
        m_installer->changeVersion(m_server, m_version->currentData().toString());
    });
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
        emit done(s);
        accept();
    });
    load();
}

void VersionDialog::load()
{
    m_retry->hide();
    m_version->clear();
    m_version->setPlaceholderText(tr("Загружаю список…"));
    m_status->clear();
    QPointer<VersionDialog> self(this);
    m_catalog->versions(m_server.core, [this, self](const QStringList &versions, const QString &error) {
        if (!self)
            return;
        const bool hasWorld = !m_server.worldDirs().isEmpty();
        const auto current = QVersionNumber::fromString(m_server.version);
        for (const QString &v : versions)
            if (!hasWorld || QVersionNumber::fromString(v) >= current)
                m_version->addItem(v == m_server.version ? tr("%1 (текущая)").arg(v) : v, v);
        m_version->setPlaceholderText(tr("Список не загрузился"));
        m_retry->setVisible(!error.isEmpty());
        if (!error.isEmpty()) {
            m_status->setText(error);
            Theme::restyle(m_status, "role", "warn");
        }
        if (m_version->count())
            m_version->setCurrentIndex(0);
        updateState();
    });
    updateState();
}

void VersionDialog::updateState()
{
    const bool same = m_version->currentData().toString() == m_server.version;
    m_version->setEnabled(!m_busy);
    m_apply->setText(same ? tr("Обновить сборку") : tr("Сменить версию"));
    m_apply->setEnabled(!m_busy && m_version->currentIndex() >= 0);
}

void VersionDialog::reject()
{
    if (m_busy)
        m_installer->cancel();
    m_busy = false;
    QDialog::reject();
}
