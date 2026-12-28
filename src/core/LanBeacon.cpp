#include "LanBeacon.h"
#include <QVariant>

LanBeacon::LanBeacon(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(1500); // как у самой игры
    connect(&m_timer, &QTimer::timeout, this, &LanBeacon::send);
}

QByteArray LanBeacon::message(const QString &motd, int port)
{
    QString text = motd.simplified();
    text.remove("[MOTD]").remove("[/MOTD]").remove("[AD]").remove("[/AD]");
    if (text.isEmpty())
        text = "Minecraft Server";
    return "[MOTD]" + text.left(200).toUtf8() + "[/MOTD][AD]" + QByteArray::number(port) + "[/AD]";
}

void LanBeacon::start(const QString &motd, int port)
{
    m_message = message(motd, port);
    if (m_socket.state() != QAbstractSocket::BoundState) {
        m_socket.bind(QHostAddress(QHostAddress::AnyIPv4), 0);
        m_socket.setSocketOption(QAbstractSocket::MulticastLoopbackOption, QVariant(1)); // игра на этом же компьютере
        m_socket.setSocketOption(QAbstractSocket::MulticastTtlOption, QVariant(1));      // не дальше домашней сети
    }
    send();
    m_timer.start();
}

void LanBeacon::stop()
{
    m_timer.stop();
    m_socket.close();
}

void LanBeacon::send()
{
    m_socket.writeDatagram(m_message, group(), kPort); // без сети просто не отправится
}
