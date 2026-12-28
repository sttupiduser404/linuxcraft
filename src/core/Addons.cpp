#include "Addons.h"
#include "Endpoints.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QUrlQuery>
#include <algorithm>
#include <utility>

static const char *kIndex = "/linuxcraft-addons.json";

Addons::Addons(const ServerInfo &server, QObject *parent) : QObject(parent), m_server(server) {}

QStringList Addons::loaders(Core core)
{
    switch (core) {
    case Core::Paper: return {"paper", "spigot", "bukkit"};
    case Core::Fabric: return {"fabric"};
    case Core::Forge: return {"forge"};
    case Core::NeoForge: return {"neoforge"};
    case Core::Vanilla: break;
    }
    return {};
}

// Имя приходит из сети: оно не должно указывать за пределы папки.
QString Addons::safeFileName(const QString &name)
{
    if (name.contains('/') || name.contains('\\') || name.startsWith('.') || name.size() > 200
        || !name.endsWith(".jar", Qt::CaseInsensitive))
        return {};
    for (const QChar c : name)
        if (c.unicode() < 0x20)
            return {};
    return name;
}

static QString jsonList(const QStringList &items)
{
    return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(items)).toJson(QJsonDocument::Compact));
}

static QUrl api(const QString &path, const QList<std::pair<QString, QString>> &query = {})
{
    QUrl url(Endpoints::modrinth() + "/v2" + path);
    QUrlQuery q;
    for (const auto &[key, value] : query)
        q.addQueryItem(key, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    if (!query.isEmpty())
        url.setQuery(q);
    return url;
}

void Addons::search(const QString &query, int offset, SearchCallback done)
{
    QStringList kinds;
    for (const QString &l : loaders(m_server.core))
        kinds << "categories:" + l;
    QJsonArray facets{QJsonArray::fromStringList(kinds), QJsonArray{"versions:" + m_server.version},
                      QJsonArray{"server_side!=unsupported"}};
    if (m_server.core != Core::Paper)
        facets << QJsonArray{"project_type:mod"};
    m_searchHttp.abortAll(); // нужен ответ только на последний запрос
    m_searchHttp.getJson(api("/search", {{"query", query.trimmed()}, {"limit", "20"}, {"offset", QString::number(offset)},
                                         {"index", query.trimmed().isEmpty() ? "downloads" : "relevance"},
                                         {"facets", QString::fromUtf8(QJsonDocument(facets).toJson(QJsonDocument::Compact))}}),
                         [done](const QJsonDocument &json, const QString &error) {
        QList<CatalogAddon> out;
        for (const QJsonValue &h : json["hits"].toArray())
            out << CatalogAddon{h["project_id"].toString(), h["title"].toString(), h["description"].toString().simplified(),
                                h["author"].toString(), h["downloads"].toInteger()};
        done(out, json["total_hits"].toInt(), error);
    });
}

void Addons::install(const QString &projectId, DoneCallback done)
{
    if (m_busy)
        return;
    m_busy = true;
    m_updating = false;
    m_done = std::move(done);
    m_queue = {projectId};
    m_seen.clear();
    m_requested = {projectId};
    m_planned.clear();
    emit progress(tr("Ищу подходящую версию"));
    plan();
}

void Addons::updateAll(DoneCallback done)
{
    if (m_busy)
        return;
    m_queue.clear();
    m_requested.clear();
    for (const InstalledAddon &a : installed())
        if (!a.projectId.isEmpty())
            m_queue << a.projectId;
    m_busy = m_updating = true;
    m_done = std::move(done);
    m_seen.clear();
    m_planned.clear();
    emit progress(tr("Проверяю обновления"));
    plan();
}

void Addons::plan()
{
    if (m_queue.isEmpty()) {
        QDir(stagingDir()).removeRecursively();
        return downloadNext(0);
    }
    const QString id = m_queue.takeFirst();
    if (m_seen.contains(id))
        return plan();
    m_seen.insert(id);

    const auto have = installed();
    const auto it = std::find_if(have.begin(), have.end(), [&](const InstalledAddon &a) { return a.projectId == id; });
    // Зависимость уже стоит под нужную версию: не трогаем.
    if (!m_updating && !m_requested.contains(id) && it != have.end() && it->gameVersion == m_server.version)
        return plan();

    m_http.getJson(api("/project/" + id), [this, id](const QJsonDocument &project, const QString &error) {
        if (!error.isEmpty())
            return finish({}, error);
        m_titles[id] = project["title"].toString(id);
        m_http.getJson(api("/project/" + id + "/version", {{"loaders", jsonList(loaders(m_server.core))},
                                                          {"game_versions", jsonList({m_server.version})}}),
                       [this, id](const QJsonDocument &json, const QString &error) {
            if (!error.isEmpty())
                return finish({}, error);
            // Список идёт от новых к старым. Релиз важнее бет.
            QJsonObject best;
            for (const QJsonValue &v : json.array()) {
                if (best.isEmpty())
                    best = v.toObject();
                if (v["version_type"].toString() == "release") {
                    best = v.toObject();
                    break;
                }
            }
            if (best.isEmpty()) {
                if (m_updating)
                    return plan(); // останется помеченным как несовместимое
                return finish({}, tr("%1 не выпущен для %2 %3").arg(m_titles[id], coreTitle(m_server.core), m_server.version));
            }
            planVersion(id, best);
        });
    });
}

void Addons::planVersion(const QString &projectId, const QJsonObject &version)
{
    const auto have = installed();
    const bool current = std::any_of(have.begin(), have.end(), [&](const InstalledAddon &a) {
        return a.projectId == projectId && a.versionId == version["id"].toString();
    });
    QJsonValue file;
    for (const QJsonValue &f : version["files"].toArray())
        if (file.isUndefined() || f["primary"].toBool())
            file = f;
    Planned p;
    p.addon = {safeFileName(file["filename"].toString()), m_titles[projectId], projectId,
               version["id"].toString(), version["version_number"].toString(), m_server.version};
    p.url = QUrl(file["url"].toString());
    p.checksum = {QCryptographicHash::Sha512, file["hashes"]["sha512"].toString()};
    if (p.addon.file.isEmpty() || p.url.isEmpty() || p.checksum.hex.isEmpty())
        return finish({}, tr("У %1 нет подходящего файла").arg(m_titles[projectId]));
    if (!current)
        m_planned << p;
    else if (m_updating) // та же сборка подходит и новой версии игры
        m_planned << Planned{p.addon, {}, {}};

    for (const QJsonValue &d : version["dependencies"].toArray())
        if (d["dependency_type"].toString() == "required" && !d["project_id"].toString().isEmpty())
            m_queue << d["project_id"].toString();
    plan();
}

void Addons::downloadNext(int index)
{
    if (index >= m_planned.size())
        return commit();
    const Planned &p = m_planned[index];
    if (p.url.isEmpty())
        return downloadNext(index + 1);
    emit progress(tr("Скачиваю %1").arg(p.addon.title));
    m_http.download(p.url, stagingDir() + "/" + p.addon.file, p.checksum, {}, [this, index](const QString &error) {
        if (!error.isEmpty())
            return finish({}, error);
        downloadNext(index + 1);
    });
}

void Addons::commit()
{
    const QString dir = m_server.addonsDir();
    QDir().mkpath(dir);
    QList<InstalledAddon> index = readIndex();
    QStringList names;
    for (const Planned &p : m_planned) {
        const auto old = std::find_if(index.begin(), index.end(),
                                      [&](const InstalledAddon &a) { return a.projectId == p.addon.projectId; });
        if (p.url.isEmpty()) {
            if (old != index.end())
                old->gameVersion = p.addon.gameVersion;
            continue;
        }
        const QString target = dir + "/" + p.addon.file;
        if (old != index.end()) {
            QFile::remove(dir + "/" + old->file);
            index.erase(old);
        }
        QFile::remove(target);
        if (!QFile::rename(stagingDir() + "/" + p.addon.file, target)) {
            writeIndex(index);
            return finish(names, tr("Не могу записать %1").arg(target));
        }
        index << p.addon;
        names << p.addon.title;
    }
    if (!writeIndex(index))
        return finish(names, tr("Не могу записать %1").arg(m_server.dir + kIndex));
    finish(names, {});
}

void Addons::finish(const QStringList &names, const QString &error)
{
    m_busy = false;
    QDir(stagingDir()).removeRecursively();
    emit changed();
    if (auto done = std::exchange(m_done, nullptr))
        done(names, error);
}

bool Addons::remove(const InstalledAddon &addon, QString *error)
{
    const QString path = m_server.addonsDir() + "/" + safeFileName(addon.file);
    if (safeFileName(addon.file).isEmpty() || (!QFile::moveToTrash(path) && !QFile::remove(path))) {
        if (error)
            *error = tr("Не могу удалить %1").arg(addon.file);
        return false;
    }
    QList<InstalledAddon> index = readIndex();
    index.removeIf([&](const InstalledAddon &a) { return a.file == addon.file; });
    writeIndex(index);
    emit changed();
    return true;
}

QList<InstalledAddon> Addons::installed() const
{
    QList<InstalledAddon> out;
    if (m_server.addonsDir().isEmpty())
        return out;
    const QList<InstalledAddon> index = readIndex();
    for (const QString &file : QDir(m_server.addonsDir()).entryList({"*.jar"}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
        const auto it = std::find_if(index.begin(), index.end(), [&](const InstalledAddon &a) { return a.file == file; });
        out << (it != index.end() ? *it : InstalledAddon{file, QFileInfo(file).completeBaseName(), {}, {}, {}, {}});
    }
    return out;
}

QList<InstalledAddon> Addons::readIndex() const
{
    QList<InstalledAddon> out;
    QFile f(m_server.dir + kIndex);
    if (!f.open(QIODevice::ReadOnly))
        return out;
    for (const QJsonValue &a : QJsonDocument::fromJson(f.readAll()).array())
        out << InstalledAddon{a["file"].toString(), a["title"].toString(), a["project"].toString(), a["version"].toString(),
                              a["number"].toString(), a["game"].toString()};
    return out;
}

bool Addons::writeIndex(const QList<InstalledAddon> &list) const
{
    QJsonArray out;
    for (const InstalledAddon &a : list)
        out << QJsonObject{{"file", a.file}, {"title", a.title}, {"project", a.projectId}, {"version", a.versionId},
                           {"number", a.versionNumber}, {"game", a.gameVersion}};
    QSaveFile f(m_server.dir + kIndex);
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(out).toJson()) > 0 && f.commit();
}
