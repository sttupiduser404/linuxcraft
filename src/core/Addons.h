#pragma once
#include "Http.h"
#include "ServerStore.h"
#include <QHash>
#include <QSet>

struct CatalogAddon {
    QString projectId, title, description, author;
    qint64 downloads = 0;
};

struct InstalledAddon {
    QString file;         // имя файла в папке plugins или mods
    QString title;
    QString projectId;    // пусто: файл положили вручную
    QString versionId, versionNumber;
    QString gameVersion;  // под какую версию игры поставлено
};

// Плагины и моды с Modrinth для одного сервера.
class Addons : public QObject {
    Q_OBJECT
public:
    using SearchCallback = std::function<void(const QList<CatalogAddon> &found, int total, const QString &error)>;
    using DoneCallback = std::function<void(const QStringList &installed, const QString &error)>;

    explicit Addons(const ServerInfo &server, QObject *parent = nullptr);
    void setServer(const ServerInfo &server) { m_server = server; }

    void search(const QString &query, int offset, SearchCallback done);
    // Ставит дополнение вместе с обязательными зависимостями. Либо всё, либо ничего.
    void install(const QString &projectId, DoneCallback done);
    // Находит новые версии для всего, что поставлено из каталога.
    void updateAll(DoneCallback done);
    bool remove(const InstalledAddon &addon, QString *error = nullptr);
    QList<InstalledAddon> installed() const;
    bool busy() const { return m_busy; }

    static QStringList loaders(Core core);
    static QString safeFileName(const QString &name);

signals:
    void progress(const QString &text);
    void changed();

private:
    struct Planned {
        InstalledAddon addon;
        QUrl url;
        Checksum checksum;
    };
    void plan();
    void planVersion(const QString &projectId, const QJsonObject &version);
    void downloadNext(int index);
    void commit();
    void finish(const QStringList &installed, const QString &error);
    QList<InstalledAddon> readIndex() const;
    bool writeIndex(const QList<InstalledAddon> &list) const;
    QString stagingDir() const { return m_server.dir + "/.linuxcraft-addons"; }

    ServerInfo m_server;
    Http m_http, m_searchHttp;
    QStringList m_queue;
    QSet<QString> m_seen, m_requested;
    QHash<QString, QString> m_titles;
    QList<Planned> m_planned;
    DoneCallback m_done;
    bool m_busy = false;
    bool m_updating = false;
};
