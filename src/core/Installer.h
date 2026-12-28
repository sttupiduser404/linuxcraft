#pragma once
#include "JavaRuntime.h"
#include "Properties.h"
#include "VersionCatalog.h"
#include <QProcess>

// Создаёт сервер или меняет его версию: ядро, Java, eula.txt и начальный server.properties.
class Installer : public QObject {
    Q_OBJECT
public:
    explicit Installer(VersionCatalog *catalog, QObject *parent = nullptr);
    ~Installer() override;
    // Вызывать только после того, как пользователь сам принял EULA.
    void create(ServerInfo server, const Properties &initial);
    // Сервер должен быть остановлен. Перед заменой мир копируется в backups/.
    // До последнего шага старая версия остаётся рабочей.
    void changeVersion(const ServerInfo &server, const QString &version);
    void cancel();

    // Ищет, чем запускать Forge после установщика.
    static QStringList findLaunch(const QString &dir, Core core, const QString &version, const QString &build);

signals:
    void progress(const QString &stage, qint64 done, qint64 total);
    void finished(const ServerInfo &server);
    void failed(const QString &error);

private:
    void begin();
    void fail(const QString &error);
    void fetch(const ServerArtifact &artifact);
    void prepareJava();
    void backupWorld();
    void runInstaller();
    void finish();
    QString downloadPath() const { return m_server.dir + "/linuxcraft-download.jar"; }

    VersionCatalog *m_catalog;
    Http m_http;
    JavaRuntime m_java;
    QProcess m_proc;
    std::function<void(bool ok)> m_procDone;
    ServerInfo m_server;
    Properties m_initial;
    QString m_javaPath, m_backup;
    bool m_active = false;
    bool m_creating = false;
};
