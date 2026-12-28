#include "Playit.h"
#include "Endpoints.h"
#include "ServerStore.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSysInfo>
#include <signal.h>
#include <sys/prctl.h>

namespace {
constexpr const char *kAgentVersion = "2.1.1";
struct AgentBuild { const char *cpu, *asset, *sha256; };
// Версия и суммы зафиксированы: программа запустит только этот проверенный файл.
constexpr AgentBuild kAgents[] = {
    {"x86_64", "playit-linux-amd64", "b7ec3d5894257881b47b0955f67c5e23961338c934e5fdbbabfe44ad9330eb09"},
    {"arm64", "playit-linux-aarch64", "99e3ad83e8c84976be530cd16f08edf952319cb4f3a3e84d2a2117e689c6373f"},
    {"arm", "playit-linux-armv7", "0ecfa2fb75d829ee25a1f75a488fd45bb1d4828cd7b3a99092ea1257235be843"},
    {"i386", "playit-linux-i686", "78dd23b3b40c1367d92768a477b7a6c4f4c1bfd79bf02a7bbd009094e9ad6c7e"},
};
constexpr const char *kTunnelType = "minecraft-java";

QString agentPath()
{
    const QString custom = qEnvironmentVariable("LINUXCRAFT_PLAYIT_AGENT");
    return custom.isEmpty() ? QString("%1/playitd-%2").arg(Paths::playitDir(), kAgentVersion) : custom;
}
}

Playit::Playit(QObject *parent) : QObject(parent)
{
    m_claimTimer.setInterval(1500);
    connect(&m_claimTimer, &QTimer::timeout, this, &Playit::pollClaim);
    connect(&m_pollTimer, &QTimer::timeout, this, &Playit::refresh);
    m_restartTimer.setSingleShot(true);
    connect(&m_restartTimer, &QTimer::timeout, this, &Playit::startAgent);

    m_agent.setProcessChannelMode(QProcess::MergedChannels);
    m_agent.setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGTERM); });
    connect(&m_agent, &QProcess::readyRead, this, [this] { m_agent.readAll(); });
    connect(&m_agent, &QProcess::finished, this, [this] {
        if (!m_wanted)
            return;
        if (++m_restarts > 5) {
            m_pollTimer.stop();
            return set(State::Failed, tr("Агент playit постоянно закрывается. Подробности в %1")
                                          .arg(Paths::playitDir() + "/agent.log"));
        }
        set(State::Connecting, tr("Связь прервалась, подключаюсь снова"));
        m_restartTimer.start(2000 * m_restarts);
    });
    connect(&m_agent, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_pollTimer.stop();
            set(State::Failed, tr("Не удалось запустить агент playit: %1").arg(m_agent.errorString()));
        }
    });
    loadSecret();
    m_state = isLinked() ? State::Idle : State::NotLinked;
}

Playit::~Playit()
{
    m_agent.disconnect(this);
    if (m_agent.state() != QProcess::NotRunning) {
        m_agent.terminate();
        if (!m_agent.waitForFinished(3000)) {
            m_agent.kill();
            m_agent.waitForFinished(1000);
        }
    }
}

QString Playit::secretPath() { return Paths::playitDir() + "/playit.toml"; }
QUrl Playit::tunnelsUrl() { return QUrl(Endpoints::playitSite() + "/account/tunnels"); }

void Playit::set(State s, const QString &message)
{
    if (s != State::Online)
        m_address.clear();
    m_state = s;
    m_message = message;
    emit changed();
}

void Playit::call(const QString &path, const QJsonObject &body,
                  std::function<void(const QJsonValue &, const QString &, const QString &)> done)
{
    const QByteArray auth = m_secret.isEmpty() ? QByteArray() : "Agent-Key " + m_secret.toLatin1();
    const int epoch = m_epoch;
    m_http.postJson(QUrl(Endpoints::playitApi() + path), body, auth,
                    [this, epoch, done](const QJsonDocument &json, const QString &error) {
        if (epoch != m_epoch)
            return;
        // Ответ: {"status": "success" | "fail" | "error", "data": ...}
        const QString status = json["status"].toString();
        const QJsonValue data = json["data"];
        if (status == "success")
            return done(data, {}, {});
        if (status == "fail")
            return done({}, data.isString() ? data.toString() : data["error"].toString("fail"), {});
        if (status == "error") {
            const QString type = data["type"].toString();
            const QString message = data["message"].toString();
            if (type == "auth")
                return done({}, "auth:" + message, {});
            return done({}, {}, tr("playit.gg: ошибка %1 %2").arg(type, message));
        }
        done({}, {}, error.isEmpty() ? tr("playit.gg прислал непонятный ответ") : error);
    });
}

// ---- Привязка ----

void Playit::beginLink()
{
    close();
    ++m_epoch;
    // Код, как и у официального клиента: 5 случайных байт в hex.
    QByteArray bytes(5, Qt::Uninitialized);
    for (char &b : bytes)
        b = char(QRandomGenerator::system()->bounded(256));
    m_claimCode = QString::fromLatin1(bytes.toHex());
    m_claimUrl = QUrl(Endpoints::playitSite() + "/claim/" + m_claimCode);
    set(State::Linking, tr("Войди в playit.gg и подтверди привязку"));
    pollClaim();
    m_claimTimer.start();
}

void Playit::cancelLink()
{
    if (m_state != State::Linking)
        return;
    ++m_epoch;
    m_claimTimer.stop();
    set(isLinked() ? State::Idle : State::NotLinked);
}

void Playit::pollClaim()
{
    // self-managed: агенту разрешено самому создавать и настраивать свои туннели
    call("/claim/setup", {{"code", m_claimCode}, {"agent_type", "self-managed"},
                          {"version", "linuxcraft " LINUXCRAFT_VERSION}},
         [this](const QJsonValue &data, const QString &fail, const QString &error) {
        if (m_state != State::Linking || !m_claimTimer.isActive())
            return;
        const QString step = data.toString();
        if (step == "UserAccepted") {
            m_claimTimer.stop();
            exchangeClaim();
        } else if (step == "UserRejected") {
            m_claimTimer.stop();
            set(isLinked() ? State::Idle : State::NotLinked, tr("Привязка отклонена на сайте"));
        } else if (!fail.isEmpty()) {
            m_claimTimer.stop();
            set(isLinked() ? State::Idle : State::NotLinked,
                fail == "CodeExpired" ? tr("Время вышло. Начни привязку заново")
                                      : tr("playit.gg не принял код привязки (%1)").arg(fail));
        } else if (!error.isEmpty() && m_message != error) {
            set(State::Linking, error); // сеть могла моргнуть, продолжаем опрос
        }
    });
}

void Playit::exchangeClaim()
{
    call("/claim/exchange", {{"code", m_claimCode}},
         [this](const QJsonValue &data, const QString &fail, const QString &error) {
        if (m_state != State::Linking)
            return;
        const QString key = data["secret_key"].toString();
        if (!key.isEmpty()) {
            ++m_epoch;
            if (!saveSecret(key))
                return set(State::NotLinked, tr("Не удалось сохранить ключ в %1").arg(secretPath()));
            set(State::Idle);
            emit linked();
            return;
        }
        if (fail == "CodeExpired" || fail == "UserRejected")
            return set(isLinked() ? State::Idle : State::NotLinked, tr("Привязка не завершилась. Начни заново"));
        Q_UNUSED(error);
        const int epoch = m_epoch;
        QTimer::singleShot(2000, this, [this, epoch] {
            if (epoch == m_epoch && m_state == State::Linking)
                exchangeClaim();
        });
    });
}

bool Playit::saveSecret(const QString &secret)
{
    static const QRegularExpression hex("^[0-9a-fA-F]+$");
    if (!hex.match(secret).hasMatch())
        return false;
    QSaveFile f(secretPath());
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner); // до записи ключа
    f.write("secret_key = \"" + secret.toLatin1() + "\"\n");
    if (!f.commit())
        return false;
    m_secret = secret;
    return true;
}

void Playit::loadSecret()
{
    QFile f(secretPath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    static const QRegularExpression re("secret_key\\s*=\\s*\"([0-9a-fA-F]+)\"");
    m_secret = re.match(QString::fromUtf8(f.readAll())).captured(1);
}

void Playit::unlink()
{
    close();
    ++m_epoch;
    m_claimTimer.stop();
    m_secret.clear();
    QFile::remove(secretPath());
    set(State::NotLinked);
}

// ---- Туннель ----

void Playit::open(int localPort)
{
    if (!isLinked() || m_state == State::Linking)
        return;
    if (m_wanted)
        close();
    ++m_epoch;
    m_port = localPort;
    m_wanted = true;
    m_createAttempts = m_restarts = 0;
    m_changing = m_createGaveUp = m_moveTried = false;
    set(State::Connecting, tr("Готовлю адрес для друзей"));
    ensureAgent();
}

void Playit::close()
{
    if (!m_wanted)
        return;
    m_wanted = false;
    ++m_epoch;
    m_pollTimer.stop();
    m_restartTimer.stop();
    m_http.abortAll();
    if (m_agent.state() != QProcess::NotRunning) {
        m_agent.terminate();
        if (!m_agent.waitForFinished(2000)) {
            m_agent.kill();
            m_agent.waitForFinished(1000);
        }
    }
    set(isLinked() ? State::Idle : State::NotLinked);
}

void Playit::ensureAgent()
{
    const QString path = agentPath();
    if (QFileInfo(path).isExecutable())
        return startAgent();
    const AgentBuild *build = nullptr;
    for (const AgentBuild &b : kAgents)
        if (QSysInfo::currentCpuArchitecture() == b.cpu)
            build = &b;
    if (!build) {
        m_wanted = false;
        return set(State::Failed, tr("playit не выпускает агент для процессора %1").arg(QSysInfo::currentCpuArchitecture()));
    }
    const QUrl url(QString("https://github.com/playit-cloud/playit-agent/releases/download/v%1/%2")
                       .arg(kAgentVersion, build->asset));
    const int epoch = m_epoch;
    m_http.download(url, path, {QCryptographicHash::Sha256, build->sha256}, {}, [this, path, epoch](const QString &error) {
        if (epoch != m_epoch)
            return;
        if (!error.isEmpty()) {
            m_wanted = false;
            return set(State::Failed, error);
        }
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        startAgent();
    });
}

void Playit::startAgent()
{
    if (!m_wanted || m_agent.state() != QProcess::NotRunning)
        return;
    const QString dir = Paths::playitDir();
    QFile::remove(dir + "/agent.sock");
    // Ключ передаём файлом: аргументы командной строки видны другим пользователям.
    m_agent.start(agentPath(), {"--secret-path", secretPath(), "--socket-path", dir + "/agent.sock",
                                "--log-path", dir + "/agent.log"});
    m_pollTimer.start(3000);
    refresh();
}

QJsonObject Playit::agentConfig() const
{
    return {{"fields", QJsonArray{QJsonObject{{"name", "local_ip"}, {"value", "127.0.0.1"}},
                                  QJsonObject{{"name", "local_port"}, {"value", QString::number(m_port)}}}}};
}

void Playit::refresh()
{
    if (!m_wanted)
        return;
    call("/v1/agents/rundata", {}, [this](const QJsonValue &data, const QString &fail, const QString &error) {
        if (!m_wanted)
            return;
        if (fail.startsWith("auth:")) {
            const QString why = fail.mid(5);
            if (why == "InvalidAgentKey" || why == "NoLongerValid" || why == "AccountDoesNotExist") {
                unlink();
                return set(State::NotLinked, tr("playit.gg больше не принимает ключ. Привяжи аккаунт заново"));
            }
            return set(State::Connecting, tr("playit.gg не пускает агент (%1)").arg(why));
        }
        if (!error.isEmpty()) {
            // Уже открытый туннель держит агент, поэтому адрес из-за сбоя опроса не прячем.
            if (m_state != State::Online)
                set(State::Connecting, error);
            return;
        }
        handleRunData(data);
    });
}

void Playit::handleRunData(const QJsonValue &data)
{
    if (m_changing || m_agent.state() == QProcess::NotRunning)
        return;
    const QJsonArray tunnels = data["tunnels"].toArray();
    QJsonValue other;
    for (const QJsonValue &t : tunnels) {
        if (t["tunnel_type"].toString() != kTunnelType)
            continue;
        int port = 25565; // так агент понимает пустой local_port у minecraft-java
        for (const QJsonValue &f : t["agent_config"]["fields"].toArray())
            if (f["name"].toString() == "local_port" && f["value"].toString().toInt() > 0)
                port = f["value"].toString().toInt();
        if (port != m_port) {
            other = t;
            continue;
        }
        const QString disabled = t["disabled_reason"].toString();
        if (!disabled.isEmpty())
            return set(State::NeedsTunnel, tr("Туннель отключён на playit.gg: %1").arg(disabled));
        const QString address = t["display_address"].toString();
        if (address.isEmpty())
            return;
        m_restarts = 0;
        if (m_state != State::Online || m_address != address) {
            m_address = address;
            m_pollTimer.setInterval(30000);
            set(State::Online);
        }
        return;
    }
    m_pollTimer.setInterval(3000);
    for (const QJsonValue &t : data["pending"].toArray())
        if (t["tunnel_type"].toString() == kTunnelType)
            return set(State::Connecting, tr("playit.gg выделяет адрес"));

    if (!other.isUndefined() && !other.isNull()) {
        if (!m_moveTried)
            return moveTunnel(other["id"].toString());
        return set(State::NeedsTunnel, tr("Поставь у туннеля на playit.gg локальный порт %1").arg(m_port));
    }
    if (m_createGaveUp)
        return;
    createTunnel(data["agent_id"].toString());
}

void Playit::createTunnel(const QString &agentId)
{
    m_changing = true;
    set(State::Connecting, tr("Создаю туннель"));
    const QJsonObject body{
        {"name", "LinuxCraft"},
        {"ports", QJsonObject{{"type", "tunnel-type"}, {"details", kTunnelType}}},
        {"origin", QJsonObject{{"type", "agent"},
                               {"data", QJsonObject{{"agent_id", agentId}, {"config", agentConfig()}}}}},
        {"enabled", true},
        {"alloc", QJsonValue::Null},
        {"firewall_id", QJsonValue::Null}};
    call("/v1/tunnels/create", body, [this](const QJsonValue &, const QString &fail, const QString &error) {
        m_changing = false;
        if (fail.isEmpty() && error.isEmpty())
            return set(State::Connecting, tr("playit.gg выделяет адрес"));
        // Сразу после привязки сайт ещё не знает версию агента, поэтому несколько попыток.
        if (++m_createAttempts < 4)
            return;
        m_createGaveUp = true;
        if (fail == "RequiresVerifiedAccount" || fail == "auth:EmailMustBeVerified"
            || fail == "auth:GuestAccountNotAllowed")
            set(State::NeedsTunnel, tr("Подтверди почту на playit.gg, потом создай туннель Minecraft Java"));
        else
            set(State::NeedsTunnel, tr("Создай на playit.gg туннель Minecraft Java с локальным портом %1. "
                                       "Адрес появится здесь сам (%2)")
                                        .arg(m_port).arg(fail.isEmpty() ? error : fail));
    });
}

void Playit::moveTunnel(const QString &tunnelId)
{
    m_changing = m_moveTried = true;
    set(State::Connecting, tr("Переключаю туннель на порт %1").arg(m_port));
    call("/v1/tunnels/config", {{"tunnel_id", tunnelId}, {"new_agent_id", QJsonValue::Null}, {"new_config", agentConfig()}},
         [this](const QJsonValue &, const QString &, const QString &) {
        m_changing = false; // результат покажет следующий опрос
        QTimer::singleShot(500, this, &Playit::refresh);
    });
}
