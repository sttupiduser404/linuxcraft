#include "ServerStore.h"
#include "Properties.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFileInfo>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <unistd.h>

static const char *kMeta = "/linuxcraft.json";
static const char *kOldMeta = "/cubedock.json"; // имя до переименования программы

QString coreId(Core c)
{
    switch (c) {
    case Core::Vanilla: return "vanilla";
    case Core::Paper: return "paper";
    case Core::Fabric: return "fabric";
    case Core::Forge: return "forge";
    case Core::NeoForge: return "neoforge";
    }
    return {};
}

QString coreTitle(Core c)
{
    switch (c) {
    case Core::Vanilla: return "Vanilla";
    case Core::Paper: return "Paper";
    case Core::Fabric: return "Fabric";
    case Core::Forge: return "Forge";
    case Core::NeoForge: return "NeoForge";
    }
    return {};
}

std::optional<Core> coreFromId(const QString &id)
{
    for (Core c : kAllCores)
        if (coreId(c) == id)
            return c;
    return std::nullopt;
}

QString ServerInfo::addonsDir() const
{
    if (core == Core::Vanilla)
        return {};
    return dir + (core == Core::Paper ? "/plugins" : "/mods");
}

QStringList ServerInfo::worldDirs() const
{
    const QString level = Properties::load(propertiesPath()).value("level-name", "world");
    QStringList out;
    for (const char *suffix : {"", "_nether", "_the_end"}) {
        const QString path = QDir::cleanPath(dir + "/" + level + suffix);
        if (path.startsWith(dir + "/") && QFileInfo(path + (*suffix ? "" : "/level.dat")).exists())
            out << path;
    }
    return out;
}

bool ServerInfo::save(QString *error) const
{
    QJsonObject o{{"name", name}, {"core", coreId(core)}, {"version", version}, {"build", build},
                  {"java", javaMajor}, {"ramMb", ramMb}, {"share", share}};
    if (!launch.isEmpty())
        o["launch"] = QJsonArray::fromStringList(launch);
    if (pendingPvp)
        o["pendingPvp"] = *pendingPvp;
    QSaveFile f(dir + kMeta);
    if (f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0 && f.commit())
        return true;
    if (error)
        *error = f.errorString();
    return false;
}

std::optional<ServerInfo> ServerInfo::load(const QString &dir)
{
    QFile f(dir + (QFile::exists(dir + kMeta) ? kMeta : kOldMeta));
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const auto core = coreFromId(o["core"].toString());
    if (!core || o["version"].toString().isEmpty())
        return std::nullopt;
    ServerInfo s;
    s.dir = dir;
    s.name = o["name"].toString();
    s.core = *core;
    s.version = o["version"].toString();
    s.build = o["build"].toString();
    s.javaMajor = o["java"].toInt(21);
    s.ramMb = std::max(512, o["ramMb"].toInt(2048));
    s.share = o["share"].toBool(true);
    for (const QJsonValue &v : o["launch"].toArray())
        s.launch << v.toString();
    if (o.contains("pendingPvp"))
        s.pendingPvp = o["pendingPvp"].toBool();
    return s;
}

namespace Paths {
static QString make(const QString &path)
{
    QDir().mkpath(path);
    return path;
}
bool migrateOldData()
{
    const QString root = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString from = root + "/cubedock", to = root + "/linuxcraft";
    if (!QFileInfo(from).isDir() || QFileInfo::exists(to))
        return true;
    QLockFile old(from + "/cubedock.lock"); // старая версия может ещё работать
    old.setStaleLockTime(0);
    if (!old.tryLock(100))
        return false;
    old.unlock();
    return QDir().rename(from, to);
}
QString data()
{
    return make(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/linuxcraft");
}
QString servers() { return make(data() + "/servers"); }
QString java() { return make(data() + "/java"); }
QString playitDir()
{
    const QString p = make(data() + "/playit");
    QFile::setPermissions(p, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return p;
}
QString webProfile()
{
    const QString p = make(data() + "/web");
    QFile::setPermissions(p, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return p;
}
}

QList<ServerInfo> ServerStore::list()
{
    QList<ServerInfo> out;
    const QDir root(Paths::servers());
    for (const QString &d : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        if (auto s = ServerInfo::load(root.filePath(d)))
            out << *s;
    return out;
}

QString ServerStore::uniqueDir(const QString &name)
{
    // Только ASCII: Java в системе без UTF-8 спотыкается о русские пути.
    static const QString from = QString::fromUtf8("абвгдеёжзийклмнопрстуфхцчшщъыьэюя");
    static const QStringList to = QString("a b v g d e e zh z i y k l m n o p r s t u f h c ch sh sch _ y _ e yu ya").split(' ');
    QString slug;
    for (const QChar c : name.trimmed().left(48).toLower()) {
        const qsizetype i = from.indexOf(c);
        if (i >= 0)
            slug += to[i] == "_" ? QString() : to[i];
        else
            slug += c.unicode() < 128 && (c.isLetterOrNumber() || c == '_') ? c : QChar('-');
    }
    while (slug.startsWith('-'))
        slug.remove(0, 1);
    if (slug.isEmpty())
        slug = "server";
    const QDir root(Paths::servers());
    QString candidate = slug;
    for (int i = 2; root.exists(candidate); ++i)
        candidate = QString("%1-%2").arg(slug).arg(i);
    return root.filePath(candidate);
}

int totalRamMb()
{
    return int(qint64(sysconf(_SC_PHYS_PAGES)) * sysconf(_SC_PAGE_SIZE) / (1024 * 1024));
}

int recommendedRamMb()
{
    return std::clamp(totalRamMb() / 4 / 512 * 512, 1024, 6144);
}
