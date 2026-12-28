#pragma once
#include "JavaRuntime.h"
#include "Properties.h"
#include "VersionCatalog.h"

// Создаёт сервер: ядро, Java, eula.txt и начальный server.properties.
class Installer : public QObject {
    Q_OBJECT
public:
    explicit Installer(VersionCatalog *catalog, QObject *parent = nullptr);
    // Вызывать только после того, как пользователь сам принял EULA.
    void create(ServerInfo server, const Properties &initial);
    void cancel();

signals:
    void progress(const QString &stage, qint64 done, qint64 total);
    void finished(const ServerInfo &server);
    void failed(const QString &error);

private:
    void fail(const QString &error);
    void writeFiles();
    VersionCatalog *m_catalog;
    Http m_http;
    JavaRuntime m_java;
    ServerInfo m_server;
    Properties m_initial;
    bool m_active = false;
};
