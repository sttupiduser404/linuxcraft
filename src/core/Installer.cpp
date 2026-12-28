#include "Installer.h"
#include <QDir>
#include <QFile>
#include <QPointer>

Installer::Installer(VersionCatalog *catalog, QObject *parent) : QObject(parent), m_catalog(catalog) {}

void Installer::fail(const QString &error)
{
    if (!m_active)
        return;
    m_active = false;
    m_http.abortAll();
    if (!m_server.dir.isEmpty())
        QDir(m_server.dir).removeRecursively(); // папку создали мы сами в create()
    emit failed(error);
}

void Installer::cancel() { fail({}); }

void Installer::create(ServerInfo server, const Properties &initial)
{
    m_active = true;
    m_initial = initial;
    m_server = std::move(server);
    m_server.dir = ServerStore::uniqueDir(m_server.name);
    if (!QDir().mkpath(m_server.dir)) {
        m_server.dir.clear();
        return fail(tr("Не могу создать папку сервера"));
    }

    emit progress(tr("Ищу %1 %2").arg(coreTitle(m_server.core), m_server.version), 0, 0);
    QPointer<Installer> self(this);
    m_catalog->resolve(m_server.core, m_server.version, [this, self](const ServerArtifact &a, const QString &error) {
        if (!self || !m_active)
            return;
        if (!error.isEmpty())
            return fail(error);
        m_server.build = a.build;
        m_server.javaMajor = a.javaMajor;
        m_http.download(a.url, m_server.jarPath(), a.checksum,
            [this](qint64 d, qint64 t) { emit progress(tr("Скачиваю сервер"), d, t); },
            [this](const QString &error) {
                if (!m_active)
                    return;
                if (!error.isEmpty())
                    return fail(error);
                QFile jar(m_server.jarPath());
                if (!jar.open(QIODevice::ReadOnly) || jar.read(2) != "PK")
                    return fail(tr("Скачался не серверный файл. Попробуй ещё раз позже"));
                jar.close();
                emit progress(tr("Проверяю Java %1").arg(m_server.javaMajor), 0, 0);
                m_java.ensure(m_server.javaMajor,
                    [this](qint64 d, qint64 t) {
                        if (m_active)
                            emit progress(tr("Скачиваю Java %1").arg(m_server.javaMajor), d, t);
                    },
                    [this](const QString &, const QString &error) {
                        if (!m_active)
                            return;
                        if (!error.isEmpty())
                            return fail(error);
                        writeFiles();
                    });
            });
    });
}

void Installer::writeFiles()
{
    QFile eula(m_server.dir + "/eula.txt");
    QString error;
    if (!eula.open(QIODevice::WriteOnly) || eula.write("eula=true\n") < 0)
        return fail(tr("Не могу записать eula.txt: %1").arg(eula.errorString()));
    eula.close();
    if (!m_initial.save(m_server.propertiesPath(), &error) || !m_server.save(&error))
        return fail(tr("Не могу сохранить настройки: %1").arg(error));
    m_active = false;
    emit finished(m_server);
}
