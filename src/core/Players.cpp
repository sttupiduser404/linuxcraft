#include "Players.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <algorithm>
#include <tuple>

bool Players::validName(const QString &name)
{
    // Точка и звёздочка в начале: так Geyser помечает игроков с Bedrock.
    static const QRegularExpression re("^[.*]?[A-Za-z0-9_]{1,16}$");
    return re.match(name).hasMatch();
}

QList<PlayerInfo> Players::read(const QString &dir, const QStringList &online)
{
    QMap<QString, PlayerInfo> all; // ключ в нижнем регистре
    auto at = [&](const QString &name) -> PlayerInfo & {
        PlayerInfo &p = all[name.toLower()];
        if (p.name.isEmpty())
            p.name = name;
        return p;
    };
    auto each = [&](const char *file, auto apply) {
        QFile f(dir + "/" + file);
        if (!f.open(QIODevice::ReadOnly))
            return;
        for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array())
            if (validName(v["name"].toString()))
                apply(at(v["name"].toString()));
    };
    for (const QString &n : online)
        if (validName(n))
            at(n).online = true;
    each("ops.json", [](PlayerInfo &p) { p.op = true; });
    each("whitelist.json", [](PlayerInfo &p) { p.whitelisted = true; });
    each("banned-players.json", [](PlayerInfo &p) { p.banned = true; });
    each("usercache.json", [](PlayerInfo &) {}); // кто заходил раньше

    QList<PlayerInfo> out = all.values();
    std::stable_sort(out.begin(), out.end(), [](const PlayerInfo &a, const PlayerInfo &b) {
        return std::tuple(!a.online, !a.op) < std::tuple(!b.online, !b.op);
    });
    return out;
}
