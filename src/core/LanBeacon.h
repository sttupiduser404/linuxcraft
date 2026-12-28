#pragma once
#include <QHostAddress>
#include <QTimer>
#include <QUdpSocket>

// Объявляет сервер в домашней сети так же, как это делает игра в режиме «Открыть для сети»,
// поэтому он сам появляется в списке локальных серверов Minecraft.
class LanBeacon : public QObject {
    Q_OBJECT
public:
    explicit LanBeacon(QObject *parent = nullptr);
    void start(const QString &motd, int port);
    void stop();

    static QByteArray message(const QString &motd, int port);
    static QHostAddress group() { return QHostAddress("224.0.2.60"); }
    static constexpr quint16 kPort = 4445;

private:
    void send();
    QUdpSocket m_socket;
    QTimer m_timer;
    QByteArray m_message;
};
