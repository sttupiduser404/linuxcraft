#include "Http.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QNetworkReply>
#include <memory>

namespace {
QString describe(QNetworkReply *r)
{
    const QString host = r->url().host();
    const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 429)
        return Http::tr("%1 просит подождать: слишком много запросов").arg(host);
    if (status >= 400)
        return Http::tr("%1 ответил ошибкой %2").arg(host).arg(status);
    if (r->error() == QNetworkReply::HostNotFoundError)
        return Http::tr("Нет связи с %1. Проверь интернет").arg(host);
    return Http::tr("%1: %2").arg(host, r->errorString());
}
}

Http::Http(QObject *parent) : QObject(parent) {}

Http::~Http() { abortAll(); }

void Http::abortAll()
{
    const auto replies = m_net.findChildren<QNetworkReply *>();
    for (QNetworkReply *r : replies) {
        r->disconnect();
        r->abort();
        r->deleteLater();
    }
}

QNetworkRequest Http::request(const QUrl &url) const
{
    QNetworkRequest req(url);
    // PaperMC требует понятный User-Agent с контактом.
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("LinuxCraft/" LINUXCRAFT_VERSION " (" LINUXCRAFT_CONTACT ")"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(30000); // обрыв, если данные не идут 30 секунд
    return req;
}

void Http::handleJson(QNetworkReply *reply, JsonCallback done)
{
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        QJsonParseError parse;
        const QJsonDocument json = QJsonDocument::fromJson(body, &parse);
        const bool parsed = parse.error == QJsonParseError::NoError;
        if (reply->error() != QNetworkReply::NoError)
            done(parsed ? json : QJsonDocument(), describe(reply));
        else if (!parsed)
            done({}, tr("%1 прислал непонятный ответ").arg(reply->url().host()));
        else
            done(json, {});
    });
}

void Http::getJson(const QUrl &url, JsonCallback done)
{
    handleJson(m_net.get(request(url)), std::move(done));
}

void Http::getText(const QUrl &url, std::function<void(const QString &, const QString &)> done)
{
    QNetworkReply *reply = m_net.get(request(url));
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError)
            done({}, describe(reply));
        else
            done(QString::fromUtf8(reply->read(4096)).trimmed(), {});
    });
}

void Http::postJson(const QUrl &url, const QJsonObject &body, const QByteArray &authorization, JsonCallback done)
{
    QNetworkRequest req = request(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    if (!authorization.isEmpty())
        req.setRawHeader("Authorization", authorization);
    handleJson(m_net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact)), std::move(done));
}

void Http::download(const QUrl &url, const QString &path, const Checksum &sum,
                    ProgressCallback progress, DoneCallback done)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    auto file = std::make_shared<QFile>(path + ".part");
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        done(tr("Не могу записать %1: %2").arg(file->fileName(), file->errorString()));
        return;
    }
    auto hash = std::make_shared<QCryptographicHash>(sum.algorithm);
    auto writeFailed = std::make_shared<bool>(false);
    QNetworkReply *reply = m_net.get(request(url));

    auto drain = [reply, file, hash, writeFailed] {
        const QByteArray chunk = reply->readAll();
        if (*writeFailed || chunk.isEmpty())
            return;
        hash->addData(chunk);
        if (file->write(chunk) != chunk.size()) {
            *writeFailed = true;
            reply->abort();
        }
    };
    connect(reply, &QNetworkReply::readyRead, this, drain);
    if (progress)
        connect(reply, &QNetworkReply::downloadProgress, this, progress);
    connect(reply, &QNetworkReply::finished, this, [=] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError)
            drain();
        const bool flushed = file->flush();
        file->close();
        QString error;
        if (*writeFailed || !flushed)
            error = tr("Не удалось сохранить файл. Проверь, хватает ли места на диске");
        else if (reply->error() != QNetworkReply::NoError)
            error = describe(reply);
        else if (!sum.hex.isEmpty()
                 && QString::fromLatin1(hash->result().toHex()).compare(sum.hex, Qt::CaseInsensitive) != 0)
            error = tr("Файл с %1 повреждён: контрольная сумма не совпала").arg(url.host());
        if (error.isEmpty()) {
            QFile::remove(path);
            if (!file->rename(path))
                error = tr("Не могу записать %1").arg(path);
        }
        if (!error.isEmpty())
            QFile::remove(path + ".part");
        done(error);
    });
}
