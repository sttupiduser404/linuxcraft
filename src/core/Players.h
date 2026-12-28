#pragma once
#include <QList>
#include <QString>
#include <QStringList>

struct PlayerInfo {
    QString name;
    bool online = false, op = false, whitelisted = false, banned = false;
    bool operator==(const PlayerInfo &) const = default;
};

namespace Players {
// Собирает список из ops.json, whitelist.json, banned-players.json и usercache.json.
QList<PlayerInfo> read(const QString &serverDir, const QStringList &online);
// Ник попадает в команду консоли, поэтому допускаем только безопасные символы.
bool validName(const QString &name);
}
