#pragma once
#include "Http.h"
#include <QProcess>
#include <QTimer>
#include <QUrl>

// Привязка аккаунта playit.gg и туннель до сервера.
//
// Привязка идёт по официальной схеме: программа придумывает код, пользователь
// подтверждает его на playit.gg, и код меняется на постоянный ключ агента.
// Пароль и куки сайта для работы туннеля не нужны.
class Playit : public QObject {
    Q_OBJECT
public:
    enum class State {
        NotLinked,      // аккаунт не привязан
        Linking,        // ждём подтверждения на сайте
        Idle,           // привязан, туннель выключен
        Connecting,     // качаем агент, запускаем, создаём туннель
        NeedsTunnel,    // автоматически создать не вышло, нужно на сайте
        Online,
        Failed
    };
    Q_ENUM(State)

    explicit Playit(QObject *parent = nullptr);
    ~Playit() override;

    State state() const { return m_state; }
    QString message() const { return m_message; }
    QString address() const { return m_address; }
    QUrl claimUrl() const { return m_claimUrl; }
    bool isLinked() const { return !m_secret.isEmpty(); }
    static QUrl tunnelsUrl();

    void beginLink();
    void cancelLink();
    void unlink();
    void open(int localPort);
    void close();

    static QString secretPath();

signals:
    void changed();
    void linked();

private:
    void set(State s, const QString &message = {});
    void call(const QString &path, const QJsonObject &body,
              std::function<void(const QJsonValue &data, const QString &failCode, const QString &error)> done);
    void pollClaim();
    void exchangeClaim();
    bool saveSecret(const QString &secret);
    void loadSecret();
    void ensureAgent();
    void startAgent();
    void refresh();
    void handleRunData(const QJsonValue &data);
    void createTunnel(const QString &agentId);
    void moveTunnel(const QString &tunnelId);
    QJsonObject agentConfig() const;

    Http m_http;
    QProcess m_agent;
    QTimer m_claimTimer, m_pollTimer, m_restartTimer;
    State m_state = State::NotLinked;
    QString m_message, m_address, m_secret, m_claimCode;
    QUrl m_claimUrl;
    int m_port = 25565;
    int m_createAttempts = 0;
    int m_restarts = 0;
    int m_epoch = 0;        // ответы на запросы прошлых сеансов отбрасываются
    bool m_wanted = false;
    bool m_changing = false;
    bool m_createGaveUp = false;
    bool m_moveTried = false;
};
