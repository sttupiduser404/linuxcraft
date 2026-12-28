#include "Installer.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QPointer>
#include <utility>

Installer::Installer(VersionCatalog *catalog, QObject *parent) : QObject(parent), m_catalog(catalog)
{
    m_proc.setProcessChannelMode(QProcess::MergedChannels);
    auto ended = [this](bool ok) {
        if (auto done = std::exchange(m_procDone, nullptr))
            done(ok);
    };
    connect(&m_proc, &QProcess::finished, this, [ended](int code, QProcess::ExitStatus st) {
        ended(st == QProcess::NormalExit && code == 0);
    });
    connect(&m_proc, &QProcess::errorOccurred, this, [ended](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            ended(false);
    });
}

Installer::~Installer()
{
    m_procDone = nullptr;
    if (m_active)
        fail({});
    m_proc.disconnect(this);
    if (m_proc.state() != QProcess::NotRunning) {
        m_proc.kill();
        m_proc.waitForFinished(3000);
    }
}

void Installer::fail(const QString &error)
{
    if (!m_active)
        return;
    m_active = false;
    m_http.abortAll();
    m_procDone = nullptr;
    if (m_proc.state() != QProcess::NotRunning) {
        m_proc.kill();
        m_proc.waitForFinished(3000);
    }
    if (m_creating && !m_server.dir.isEmpty()) {
        QDir(m_server.dir).removeRecursively(); // папку создали мы сами в create()
    } else {
        QFile::remove(downloadPath());
        if (!m_backup.isEmpty())
            QDir(m_backup).removeRecursively(); // мир на месте, копия не понадобилась
    }
    emit failed(error);
}

void Installer::cancel() { fail({}); }

void Installer::create(ServerInfo server, const Properties &initial)
{
    m_active = m_creating = true;
    m_initial = initial;
    m_server = std::move(server);
    m_server.dir = ServerStore::uniqueDir(m_server.name);
    if (!QDir().mkpath(m_server.dir)) {
        m_server.dir.clear();
        return fail(tr("Не могу создать папку сервера"));
    }
    begin();
}

void Installer::changeVersion(const ServerInfo &server, const QString &version)
{
    m_active = true;
    m_creating = false;
    m_backup.clear();
    m_server = server;
    m_server.version = version;
    begin();
}

void Installer::begin()
{
    emit progress(tr("Ищу %1 %2").arg(coreTitle(m_server.core), m_server.version), 0, 0);
    QPointer<Installer> self(this);
    m_catalog->resolve(m_server.core, m_server.version, [this, self](const ServerArtifact &a, const QString &error) {
        if (!self || !m_active)
            return;
        if (!error.isEmpty())
            return fail(error);
        fetch(a);
    });
}

void Installer::fetch(const ServerArtifact &a)
{
    m_server.build = a.build;
    m_server.javaMajor = a.javaMajor;
    m_http.download(a.url, downloadPath(), a.checksum,
        [this](qint64 d, qint64 t) { emit progress(tr("Скачиваю сервер"), d, t); },
        [this](const QString &error) {
            if (!m_active)
                return;
            if (!error.isEmpty())
                return fail(error);
            QFile jar(downloadPath());
            if (!jar.open(QIODevice::ReadOnly) || jar.read(2) != "PK")
                return fail(tr("Скачался не серверный файл. Попробуй ещё раз позже"));
            jar.close();
            prepareJava();
        });
}

void Installer::prepareJava()
{
    emit progress(tr("Проверяю Java %1").arg(m_server.javaMajor), 0, 0);
    m_java.ensure(m_server.javaMajor,
        [this](qint64 d, qint64 t) {
            if (m_active)
                emit progress(tr("Скачиваю Java %1").arg(m_server.javaMajor), d, t);
        },
        [this](const QString &java, const QString &error) {
            if (!m_active)
                return;
            if (!error.isEmpty())
                return fail(error);
            m_javaPath = java;
            if (m_creating)
                runInstaller();
            else
                backupWorld();
        });
}

void Installer::backupWorld()
{
    const QStringList worlds = m_server.worldDirs();
    if (worlds.isEmpty())
        return runInstaller();
    const auto old = ServerInfo::load(m_server.dir);
    m_backup = QString("%1/backups/%2_%3").arg(m_server.dir, QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"),
                                               old ? old->version : QString("old"));
    if (!QDir().mkpath(m_backup)) {
        m_backup.clear();
        return fail(tr("Не могу создать папку для копии мира"));
    }
    emit progress(tr("Копирую мир на всякий случай"), 0, 0);
    m_procDone = [this](bool ok) {
        if (!m_active)
            return;
        if (!ok)
            return fail(tr("Не удалось скопировать мир, версия осталась прежней. Проверь, хватает ли места на диске"));
        runInstaller();
    };
    m_proc.start("cp", QStringList{"-a", "--"} + worlds + QStringList{m_backup + "/"});
}

void Installer::runInstaller()
{
    if (!m_server.hasInstaller())
        return finish();
    emit progress(tr("Устанавливаю %1, это займёт пару минут").arg(coreTitle(m_server.core)), 0, 0);
    m_procDone = [this](bool ok) {
        if (!m_active)
            return;
        const QByteArray log = m_proc.readAll();
        QFile f(m_server.dir + "/installer.log");
        if (f.open(QIODevice::WriteOnly))
            f.write(log);
        m_server.launch = findLaunch(m_server.dir, m_server.core, m_server.version, m_server.build);
        if (!ok || m_server.launch.isEmpty()) {
            const QString last = QString::fromUtf8(log).trimmed().section('\n', -1).left(200);
            return fail(tr("Установщик %1 завершился с ошибкой: %2").arg(coreTitle(m_server.core), last));
        }
        finish();
    };
    m_proc.setWorkingDirectory(m_server.dir);
    m_proc.start(m_javaPath, {"-Djava.awt.headless=true", "-jar", downloadPath(), "--installServer"});
}

QStringList Installer::findLaunch(const QString &dir, Core core, const QString &version, const QString &build)
{
    const QString full = core == Core::Forge ? version + "-" + build : build;
    const QString args = core == Core::Forge ? "libraries/net/minecraftforge/forge/" + full + "/unix_args.txt"
                                             : "libraries/net/neoforged/neoforge/" + full + "/unix_args.txt";
    if (QFile::exists(dir + "/" + args))
        return {"@" + args};
    // До 1.17 Forge запускался обычным jar.
    for (const QString &name : {"forge-" + full + ".jar", "forge-" + full + "-universal.jar"})
        if (QFile::exists(dir + "/" + name))
            return {"-jar", name};
    return {};
}

void Installer::finish()
{
    QString error;
    if (m_creating) {
        QFile eula(m_server.dir + "/eula.txt");
        if (!eula.open(QIODevice::WriteOnly) || eula.write("eula=true\n") < 0)
            return fail(tr("Не могу записать eula.txt: %1").arg(eula.errorString()));
        eula.close();
        if (!m_initial.save(m_server.propertiesPath(), &error))
            return fail(tr("Не могу сохранить настройки: %1").arg(error));
    }
    if (m_server.hasInstaller()) {
        QFile::remove(downloadPath());
    } else {
        const QString old = m_server.jarPath() + ".old";
        QFile::remove(old);
        const bool had = QFile::rename(m_server.jarPath(), old);
        if (!QFile::rename(downloadPath(), m_server.jarPath())) {
            if (had)
                QFile::rename(old, m_server.jarPath());
            return fail(tr("Не могу записать %1").arg(m_server.jarPath()));
        }
        QFile::remove(old);
    }
    if (!m_server.save(&error))
        return fail(tr("Не могу сохранить настройки: %1").arg(error));
    m_active = false;
    m_backup.clear();
    emit finished(m_server);
}
