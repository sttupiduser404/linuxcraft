#pragma once
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <functional>

struct Checksum {
    QCryptographicHash::Algorithm algorithm = QCryptographicHash::Sha256;
    QString hex; // пусто: источник не публикует сумму
};

// Тонкая обёртка над QNetworkAccessManager. Колбэки не вызываются после удаления Http.
class Http : public QObject {
    Q_OBJECT
public:
    using JsonCallback = std::function<void(const QJsonDocument &json, const QString &error)>;
    using DoneCallback = std::function<void(const QString &error)>;
    using ProgressCallback = std::function<void(qint64 done, qint64 total)>;

    explicit Http(QObject *parent = nullptr);
    ~Http() override;

    void getJson(const QUrl &url, JsonCallback done);
    // Короткий текстовый файл, например контрольная сумма из Maven.
    void getText(const QUrl &url, std::function<void(const QString &text, const QString &error)> done);
    void postJson(const QUrl &url, const QJsonObject &body, const QByteArray &authorization, JsonCallback done);
    // Скачивает во временный файл рядом, сверяет сумму и только потом переименовывает.
    void download(const QUrl &url, const QString &path, const Checksum &sum,
                  ProgressCallback progress, DoneCallback done);
    void abortAll();

private:
    QNetworkRequest request(const QUrl &url) const;
    void handleJson(QNetworkReply *reply, JsonCallback done);
    QNetworkAccessManager m_net;
};
