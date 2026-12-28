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
        done(m_releases.isEmpty() ? tr("%1 прислал пустой список версий").arg("Mojang") : QString());
    });
}

QStringList VersionCatalog::sortedDescending(QStringList versions)
{
    std::sort(versions.begin(), versions.end(), [](const QString &a, const QString &b) {
        return QVersionNumber::fromString(a) > QVersionNumber::fromString(b);
    });
    return versions;
}

QString VersionCatalog::neoForgeGameVersion(const QString &neoforge)
{
    if (neoforge.contains("snapshot") || neoforge.contains("alpha") || neoforge.contains("craftmine"))
        return {};
    const QStringList p = neoforge.section('-', 0, 0).split('.');
    bool ok = false;
    const int major = p.value(0).toInt(&ok);
    if (!ok || p.size() < 3 || major < 20)
        return {};
    if (major < 26)
        return p[1] == "0" ? "1." + p[0] : QString("1.%1.%2").arg(p[0], p[1]);
    if (p.size() < 4)
        return {};
    return p[2] == "0" ? p[0] + "." + p[1] : p[0] + "." + p[1] + "." + p[2];
}

// Для каждой версии игры: рекомендованная или самая новая сборка загрузчика.
void VersionCatalog::forgeBuilds(Core core, std::function<void(const QHash<QString, QString> &, const QString &)> done)
{
    if (core == Core::NeoForge) {
        m_http.getJson(QUrl(Endpoints::neoforge() + "/api/maven/versions/releases/net/neoforged/neoforge"),
                       [done](const QJsonDocument &json, const QString &error) {
            QHash<QString, QString> out;
            auto rank = [](const QString &v) {
                return std::pair(!v.contains('-'), QVersionNumber::fromString(v));
            };
            for (const QJsonValue &item : json["versions"].toArray()) {
                const QString v = item.toString(), game = neoForgeGameVersion(v);
                if (!game.isEmpty() && (!out.contains(game) || rank(v) > rank(out[game])))
                    out[game] = v;
            }
            done(out, !error.isEmpty() ? error : out.isEmpty() ? tr("%1 прислал пустой список версий").arg("NeoForge") : QString());
        });
        return;
    }
    m_http.getJson(QUrl(Endpoints::forge() + "/net/minecraftforge/forge/promotions_slim.json"),
                   [done](const QJsonDocument &json, const QString &error) {
        QHash<QString, QString> out;
        const QJsonObject promos = json["promos"].toObject();
        for (auto it = promos.begin(); it != promos.end(); ++it) {
            const QString game = it.key().section('-', 0, 0);
            const bool recommended = it.key().endsWith("-recommended");
            // До 1.12.2 установщик Forge работает по-другому, такие версии не предлагаем.
            if (isRelease(game) && QVersionNumber::fromString(game) >= QVersionNumber(1, 12, 2)
                && (recommended || !out.contains(game)))
                out[game] = it.value().toString();
        }
        done(out, !error.isEmpty() ? error : out.isEmpty() ? tr("%1 прислал пустой список версий").arg("Forge") : QString());
    });
}

void VersionCatalog::resolveForge(Core core, const QString &version, int java, ArtifactCallback done)
{
    forgeBuilds(core, [=, this](const QHash<QString, QString> &builds, const QString &error) {
        const QString build = builds.value(version);
        if (!error.isEmpty() || build.isEmpty())
            return done({}, !error.isEmpty() ? error : tr("%1 не поддерживает %2").arg(coreTitle(core), version));
        const QString full = core == Core::Forge ? version + "-" + build : build;
        const QString url = core == Core::Forge
            ? QString("%1/net/minecraftforge/forge/%2/forge-%2-installer.jar").arg(Endpoints::forgeMaven(), full)
            : QString("%1/releases/net/neoforged/neoforge/%2/neoforge-%2-installer.jar").arg(Endpoints::neoforge(), full);
        m_http.getText(QUrl(url + ".sha1"), [=](const QString &sha1, const QString &error) {
            static const QRegularExpression hex("^[0-9a-fA-F]{40}$");
            const QString sum = sha1.section(' ', 0, 0);
            if (!error.isEmpty() || !hex.match(sum).hasMatch())
                return done({}, !error.isEmpty() ? error : tr("Нет контрольной суммы для %1 %2").arg(coreTitle(core), build));
            done({QUrl(url), {QCryptographicHash::Sha1, sum}, build, java}, {});
        });
    });
}

void VersionCatalog::versions(Core core, VersionsCallback done)
{
    if (core == Core::Vanilla)
        return manifest([this, done](const QString &e) { done(m_releases, e); });

    if (core == Core::Forge || core == Core::NeoForge) {
        forgeBuilds(core, [done](const QHash<QString, QString> &builds, const QString &error) {
            done(sortedDescending(builds.keys()), error);
        });
        return;
    }

    if (core == Core::Paper) {
        m_http.getJson(QUrl(Endpoints::paper() + "/v3/projects/paper"),
                       [done](const QJsonDocument &json, const QString &error) {
            QStringList out;
            const QJsonObject groups = json["versions"].toObject();
            for (const QJsonValue &group : groups)
                for (const QJsonValue &v : group.toArray())
                    if (isRelease(v.toString()))
                        out << v.toString();
            done(sortedDescending(out), !error.isEmpty() ? error : out.isEmpty() ? tr("%1 прислал пустой список версий").arg("PaperMC") : QString());
        });
        return;
    }

    m_http.getJson(QUrl(Endpoints::fabric() + "/v2/versions/game"),
                   [done](const QJsonDocument &json, const QString &error) {
        QStringList out;
        for (const QJsonValue &v : json.array())
            if (v["stable"].toBool() && isRelease(v["version"].toString()))
                out << v["version"].toString();
        done(out, !error.isEmpty() ? error : out.isEmpty() ? tr("%1 прислал пустой список версий").arg("Fabric") : QString());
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
        if (core == Core::Forge || core == Core::NeoForge)
            return resolveForge(core, version, java, done);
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
            return done({}, !error.isEmpty() ? error : tr("%1 не поддерживает %2").arg("Fabric", version));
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
