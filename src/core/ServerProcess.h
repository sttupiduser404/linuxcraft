#pragma once
#include "JavaRuntime.h"
#include "LanBeacon.h"
#include "ServerStore.h"
#include <QProcess>
#include <QStringDecoder>
#include <QTimer>

class ServerProcess : public QObject {
    Q_OBJECT
public:
    enum class State { Stopped, Preparing, Starting, Running, Stopping };
    Q_ENUM(State)

    explicit ServerProcess(QObject *parent = nullptr);
    ~ServerProcess() override;

    void start(const ServerInfo &server);
    void stop();                     // команда stop, мир сохраняется
    void kill();
    void sendCommand(const QString &command);

    State state() const { return m_state; }
    int port() const { return m_port; }
    QStringList players() const { return m_players; }

signals:
    void stateChanged(ServerProcess::State state);
    void line(const QString &text);
    void playersChanged();
    void ready();
    void failed(const QString &message);
    void stopTakesLong();

private:
    void setState(State s);
    void launch(const QString &java);
    void read();
    void handleLine(const QString &line);
    void onExit(int code, QProcess::ExitStatus status);

    QProcess m_proc;
    JavaRuntime m_java;
    QStringDecoder m_decoder{QStringDecoder::Utf8};
    QString m_buffer;
    QTimer m_stopTimer;
    LanBeacon m_beacon;
    ServerInfo m_server;
    State m_state = State::Stopped;
    QStringList m_players;
    QString m_hint;
    int m_port = 25565;
    bool m_stopRequested = false;
};
