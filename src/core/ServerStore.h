#pragma once
#include <QList>
#include <QString>
#include <QStringList>
#include <QVersionNumber>
#include <optional>

enum class Core { Vanilla, Paper, Fabric, Forge, NeoForge };
inline constexpr Core kAllCores[] = {Core::Paper, Core::Vanilla, Core::Fabric, Core::Forge, Core::NeoForge};
QString coreId(Core core);
QString coreTitle(Core core);
std::optional<Core> coreFromId(const QString &id);

struct ServerInfo {
    QString dir;            // полный путь, он же идентификатор
    QString name;
    Core core = Core::Paper;
    QString version;
    QString build;          // сборка Paper или версия загрузчика
    QStringList launch;     // аргументы Java у Forge и NeoForge, у остальных пусто
    int javaMajor = 21;
    int ramMb = 2048;
    bool share = true;      // открывать туннель при запуске
    // С 1.21.9 PvP стал игровым правилом: применяем командой после запуска.
    std::optional<bool> pendingPvp;

    bool hasInstaller() const { return core == Core::Forge || core == Core::NeoForge; }
    // Папка дополнений: plugins, mods или пусто у Vanilla
    QString addonsDir() const;
    QStringList worldDirs() const; // существующие папки мира
    QString propertiesPath() const { return dir + "/server.properties"; }
    QString jarPath() const { return dir + "/server.jar"; }
    // pvp, allow-nether, spawn-monsters и enable-command-block убраны из server.properties.
    bool usesGameRules() const
    {
        return QVersionNumber::fromString(version) >= QVersionNumber(1, 21, 9);
    }
    bool save(QString *error = nullptr) const;
    static std::optional<ServerInfo> load(const QString &dir);
};

namespace Paths {
// Программа раньше называлась CubeDock: переносит её папку, если новой ещё нет.
// false: перенести нельзя, старая версия ещё открыта.
bool migrateOldData();
QString data();          // ~/.local/share/linuxcraft
QString servers();
QString java();
QString playitDir();     // 0700, здесь ключ playit
QString webProfile();
}

class ServerStore {
public:
    static QList<ServerInfo> list();
    static QString uniqueDir(const QString &name);
};

int totalRamMb();
int recommendedRamMb();
