#pragma once
#include <QString>
#include <QtGlobal>

// Адреса внешних сервисов. Переменные окружения нужны тестам, чтобы ходить в локальную заглушку.
namespace Endpoints {
inline QString base(const char *env, const char *def)
{
    const QString v = qEnvironmentVariable(env);
    return v.isEmpty() ? QString::fromLatin1(def) : v;
}
inline QString mojang() { return base("LINUXCRAFT_MOJANG_BASE", "https://piston-meta.mojang.com"); }
inline QString paper() { return base("LINUXCRAFT_PAPER_BASE", "https://fill.papermc.io"); }
inline QString fabric() { return base("LINUXCRAFT_FABRIC_BASE", "https://meta.fabricmc.net"); }
inline QString adoptium() { return base("LINUXCRAFT_ADOPTIUM_BASE", "https://api.adoptium.net"); }
inline QString forge() { return base("LINUXCRAFT_FORGE_BASE", "https://files.minecraftforge.net"); }
inline QString forgeMaven() { return base("LINUXCRAFT_FORGE_MAVEN", "https://maven.minecraftforge.net"); }
inline QString neoforge() { return base("LINUXCRAFT_NEOFORGE_BASE", "https://maven.neoforged.net"); }
inline QString modrinth() { return base("LINUXCRAFT_MODRINTH_BASE", "https://api.modrinth.com"); }
inline QString playitApi() { return base("LINUXCRAFT_PLAYIT_API", "https://api.playit.gg"); }
inline QString playitSite() { return base("LINUXCRAFT_PLAYIT_SITE", "https://playit.gg"); }
}
