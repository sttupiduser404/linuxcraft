#pragma once
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <functional>

// Маленький HTTP-сервер для тестов: программа ходит в него вместо настоящих сервисов.
class MockHttp : public QTcpServer {
public:
    using Handler = std::function<QByteArray(const QJsonObject &body, const QByteArray &authorization)>;
    QHash<QString, Handler> routes;
    QStringList requests;
    QByteArray lastUserAgent;

    MockHttp()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, this, [this, s] { onData(s); });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
    }
    QString base() const { return QString("http://127.0.0.1:%1").arg(serverPort()); }
    void json(const QString &path, const QString &text)
    {
        routes[path] = [b = text.toUtf8()](auto &&...) { return b; };
    }

private:
    void onData(QTcpSocket *s)
    {
        QByteArray buf = s->property("buf").toByteArray() + s->readAll();
        s->setProperty("buf", buf);
        const qsizetype end = buf.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        QByteArray auth;
        qsizetype length = 0;
        const QList<QByteArray> lines = buf.left(end).split('\n');
        for (const QByteArray &l : lines) {
            const QByteArray low = l.toLower();
            const QByteArray v = l.mid(l.indexOf(':') + 1).trimmed();
            if (low.startsWith("content-length:")) length = v.toLongLong();
            if (low.startsWith("authorization:")) auth = v;
            if (low.startsWith("user-agent:")) lastUserAgent = v;
        }
        if (buf.size() < end + 4 + length)
            return;
        const QString path = QString::fromLatin1(lines[0].split(' ')[1]).section('?', 0, 0);
        requests << path;
        const auto it = routes.constFind(path);
        const bool ok = it != routes.constEnd();
        const QByteArray body = ok ? (*it)(QJsonDocument::fromJson(buf.mid(end + 4, length)).object(), auth) : "{}";
        s->write(QByteArray("HTTP/1.1 ") + (ok ? "200 OK" : "404 Not Found") + "\r\nContent-Length: "
                 + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        s->disconnectFromHost();
    }
};
