#include "VersionCatalog.h"
#include "Endpoints.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>

VersionCatalog::VersionCatalog(QObject *parent) : QObject(parent) {}

bool VersionCatalog::isRelease(const QString &v)
{
    static const QRegularExpression re("^\\d+(\\.\\d+)+$");
    return re.match(v).hasMatch();
}

int VersionCatalog::fallbackJava(const QString &version)
{
    const auto v = QVersionNumber::fromString(version);
    if (v >= QVersionNumber(26)) return 25;
    if (v >= QVersionNumber(1, 20, 5)) return 21;
    if (v >= QVersionNumber(1, 17)) return 17;
    return 8;
}

void VersionCatalog::manifest(std::function<void(const QString &)> done)
{
    if (!m_releases.isEmpty())
        return done({});
    m_http.getJson(QUrl(Endpoints::mojang() + "/mc/game/version_manifest_v2.json"),
                   [this, done](const QJsonDocument &json, const QString &error) {
        if (!error.isEmpty())
            return done(error);
        m_releases.clear();
        for (const QJsonValue &item : json["versions"].toArray()) {
            const QString id = item["id"].toString();
            m_versionUrls.insert(id, QUrl(item["url"].toString()));
            // До 1.8 серверные файлы и настройки устроены иначе, такие версии не предлагаем.
            if (item["type"].toString() == "release" && QVersionNumber::fromString(id) >= QVersionNumber(1, 8))
                m_releases << id;
        }
        done(m_releases.isEmpty() ? tr("Mojang прислал пустой список версий") : QString());
    });
}

void VersionCatalog::versions(Core core, VersionsCallback done)
{
    if (core == Core::Vanilla)
        return manifest([this, done](const QString &e) { done(m_releases, e); });

    if (core == Core::Paper) {
        m_http.getJson(QUrl(Endpoints::paper() + "/v3/projects/paper"),
                       [done](const QJsonDocument &json, const QString &error) {
            QStringList out;
            const QJsonObject groups = json["versions"].toObject();
            for (const QJsonValue &group : groups)
                for (const QJsonValue &v : group.toArray())
                    if (isRelease(v.toString()))
                        out << v.toString();
            std::sort(out.begin(), out.end(), [](const QString &a, const QString &b) {
                return QVersionNumber::fromString(a) > QVersionNumber::fromString(b);
            });
            done(out, !error.isEmpty() ? error : out.isEmpty() ? tr("PaperMC прислал пустой список версий") : QString());
        });
        return;
    }

    m_http.getJson(QUrl(Endpoints::fabric() + "/v2/versions/game"),
                   [done](const QJsonDocument &json, const QString &error) {
        QStringList out;
        for (const QJsonValue &v : json.array())
            if (v["stable"].toBool() && isRelease(v["version"].toString()))
                out << v["version"].toString();
        done(out, !error.isEmpty() ? error : out.isEmpty() ? tr("Fabric прислал пустой список версий") : QString());
    });
}

void VersionCatalog::versionInfo(const QString &version, Http::JsonCallback done)
{
    manifest([this, version, done](const QString &error) {
        if (!error.isEmpty())
            return done({}, error);
        const QUrl url = m_versionUrls.value(version);
        if (!url.isValid() || url.isEmpty())
            return done({}, tr("У Mojang нет версии %1").arg(version));
        m_http.getJson(url, done);
    });
}

void VersionCatalog::resolve(Core core, const QString &version, ArtifactCallback done)
{
    versionInfo(version, [=, this](const QJsonDocument &json, const QString &error) {
        int java = json["javaVersion"]["majorVersion"].toInt();
        if (java == 0)
            java = fallbackJava(version);
        if (java == 16) // Java 16 снята с поддержки, 1.17 работает на 17
            java = 17;

        if (core == Core::Paper)
            return resolvePaper(version, java, done);
        if (core == Core::Fabric)
            return resolveFabric(version, java, done);
        if (!error.isEmpty())
            return done({}, error);

        const QJsonValue server = json["downloads"]["server"];
        ServerArtifact a;
        a.url = QUrl(server["url"].toString());
        a.checksum = {QCryptographicHash::Sha1, server["sha1"].toString()};
        a.javaMajor = java;
        if (a.url.isEmpty() || a.checksum.hex.isEmpty())
            return done({}, tr("Для %1 Mojang не публикует серверный файл").arg(version));
        done(a, {});
    });
}

void VersionCatalog::resolvePaper(const QString &version, int java, ArtifactCallback done)
{
    m_http.getJson(QUrl(Endpoints::paper() + "/v3/projects/paper/versions/" + version + "/builds"),
                   [=](const QJsonDocument &json, const QString &error) {
        if (!error.isEmpty())
            return done({}, error);
        // Самая новая стабильная сборка, а если таких нет, просто самая новая.
        QJsonObject best;
        auto rank = [](const QJsonObject &b) {
            return std::pair(b["channel"].toString() == "STABLE" || b["channel"].toString() == "RECOMMENDED",
                             b["id"].toInt());
        };
        for (const QJsonValue &b : json.array())
            if (best.isEmpty() || rank(b.toObject()) > rank(best))
                best = b.toObject();
        const QJsonValue file = best["downloads"].toObject()["server:default"];
        ServerArtifact a;
        a.url = QUrl(file["url"].toString());
        a.checksum = {QCryptographicHash::Sha256, file["checksums"]["sha256"].toString()};
        a.build = QString::number(best["id"].toInt());
        a.javaMajor = java;
        if (a.url.isEmpty())
            return done({}, tr("Для %1 пока нет сборки Paper").arg(version));
        done(a, {});
    });
}

void VersionCatalog::resolveFabric(const QString &version, int java, ArtifactCallback done)
{
    auto pick = [](const QJsonArray &list, bool nested) {
        QString first;
        for (const QJsonValue &item : list) {
            const QJsonValue v = nested ? item["loader"] : item;
            if (first.isEmpty())
                first = v["version"].toString();
            if (v["stable"].toBool())
                return v["version"].toString();
        }
        return first;
    };
    m_http.getJson(QUrl(Endpoints::fabric() + "/v2/versions/loader/" + version),
                   [=, this](const QJsonDocument &json, const QString &error) {
        const QString loader = pick(json.array(), true);
        if (!error.isEmpty() || loader.isEmpty())
            return done({}, !error.isEmpty() ? error : tr("Fabric не поддерживает %1").arg(version));
        m_http.getJson(QUrl(Endpoints::fabric() + "/v2/versions/installer"),
                       [=](const QJsonDocument &json, const QString &error) {
            const QString installer = pick(json.array(), false);
            if (!error.isEmpty() || installer.isEmpty())
                return done({}, !error.isEmpty() ? error : tr("Не нашёл установщик Fabric"));
            ServerArtifact a;
            a.url = QUrl(QString("%1/v2/versions/loader/%2/%3/%4/server/jar")
                             .arg(Endpoints::fabric(), version, loader, installer));
            a.build = loader;
            a.javaMajor = java;
            done(a, {}); // контрольную сумму этого файла Fabric не публикует
        });
    });
}
