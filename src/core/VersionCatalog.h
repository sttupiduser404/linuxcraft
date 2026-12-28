#pragma once
#include "Http.h"
#include "ServerStore.h"
#include <QHash>
#include <QUrl>

struct ServerArtifact {
    QUrl url;
    Checksum checksum;
    QString build;
    int javaMajor = 21;
};

// Для Forge и NeoForge url ведёт на установщик, а не на готовый сервер.
// Списки версий и ссылки на серверные jar из официальных источников.
class VersionCatalog : public QObject {
    Q_OBJECT
public:
    using VersionsCallback = std::function<void(const QStringList &versions, const QString &error)>;
    using ArtifactCallback = std::function<void(const ServerArtifact &artifact, const QString &error)>;

    explicit VersionCatalog(QObject *parent = nullptr);
    void versions(Core core, VersionsCallback done);
    void resolve(Core core, const QString &version, ArtifactCallback done);

    static bool isRelease(const QString &version);
    static int fallbackJava(const QString &version);
    // 21.1.269 → 1.21.1, 26.4.1.7-beta → 26.4.1, 26.4.0.2 → 26.4
    static QString neoForgeGameVersion(const QString &neoforge);
    static QStringList sortedDescending(QStringList versions);

private:
    void manifest(std::function<void(const QString &error)> done);
    void versionInfo(const QString &version, Http::JsonCallback done);
    void resolvePaper(const QString &version, int java, ArtifactCallback done);
    void resolveFabric(const QString &version, int java, ArtifactCallback done);

    void forgeBuilds(Core core, std::function<void(const QHash<QString, QString> &builds, const QString &error)> done);
    void resolveForge(Core core, const QString &version, int java, ArtifactCallback done);

    Http m_http;
    QStringList m_releases;             // от новых к старым
    QHash<QString, QUrl> m_versionUrls;
};
