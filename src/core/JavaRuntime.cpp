#include "JavaRuntime.h"
#include "Endpoints.h"
#include "ServerStore.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrlQuery>
#include <memory>

JavaRuntime::JavaRuntime(QObject *parent) : QObject(parent) {}

int JavaRuntime::parseMajor(const QString &out)
{
    // openjdk version "21.0.1" или java version "1.8.0_392"
    static const QRegularExpression re("version \"(?:1\\.)?(\\d+)");
    const auto m = re.match(out);
    return m.hasMatch() ? m.captured(1).toInt() : 0;
}

void JavaRuntime::ensure(int major, Http::ProgressCallback progress, ReadyCallback done)
{
    const QString own = QString("%1/%2/bin/java").arg(Paths::java()).arg(major);
    if (QFileInfo(own).isExecutable())
        return done(own, {});
    checkSystem([=, this](int found, const QString &path) {
        if (found == major)
            done(path, {});
        else
            install(major, progress, done);
    });
}

void JavaRuntime::checkSystem(std::function<void(int, const QString &)> done)
{
    const QString path = QStandardPaths::findExecutable("java");
    if (path.isEmpty())
        return done(0, {});
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::finished, this, [=] {
        p->deleteLater();
        done(parseMajor(QString::fromLocal8Bit(p->readAll())), path);
    });
    connect(p, &QProcess::errorOccurred, this, [=](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            p->deleteLater();
            done(0, {});
        }
    });
    p->start(path, {"-version"});
}

void JavaRuntime::install(int major, Http::ProgressCallback progress, ReadyCallback done)
{
    const QString cpu = QSysInfo::currentCpuArchitecture();
    const QString arch = cpu == "x86_64" ? "x64" : cpu == "arm64" ? "aarch64" : cpu;
    const bool musl = !QDir("/lib").entryList({"ld-musl-*"}, QDir::Files | QDir::System).isEmpty()
                      && QDir("/lib64").entryList({"ld-linux-*"}).isEmpty()
                      && QDir("/lib").entryList({"ld-linux-*"}).isEmpty();
    QUrl url(QString("%1/v3/assets/latest/%2/hotspot").arg(Endpoints::adoptium()).arg(major));
    url.setQuery(QUrlQuery{{"architecture", arch}, {"image_type", "jre"},
                           {"os", musl ? "alpine-linux" : "linux"}, {"vendor", "eclipse"}});
    m_http.getJson(url, [=, this](const QJsonDocument &json, const QString &error) {
        const QJsonValue pkg = json[0]["binary"]["package"];
        const QUrl link(pkg["link"].toString());
        const Checksum sum{QCryptographicHash::Sha256, pkg["checksum"].toString()};
        if (!error.isEmpty() || link.isEmpty() || sum.hex.isEmpty())
            return done({}, tr("Нужна Java %1, но скачать её не вышло. Поставь её из пакетов дистрибутива. %2")
                                .arg(major).arg(error));
        const QString archive = QString("%1/jre-%2.tar.gz").arg(Paths::java()).arg(major);
        m_http.download(link, archive, sum, progress, [=, this](const QString &error) {
            if (!error.isEmpty())
                return done({}, error);
            extract(archive, QString("%1/%2").arg(Paths::java()).arg(major), done);
        });
    });
}

void JavaRuntime::extract(const QString &archive, const QString &target, ReadyCallback done)
{
    const QString tmp = target + ".tmp";
    QDir(tmp).removeRecursively();
    QDir().mkpath(tmp);
    auto *p = new QProcess(this);
    auto finish = [=](bool ok) {
        p->deleteLater();
        QFile::remove(archive);
        if (ok) {
            QDir(target).removeRecursively();
            ok = QDir().rename(tmp, target) && QFileInfo(target + "/bin/java").isExecutable();
        }
        QDir(tmp).removeRecursively();
        if (ok)
            done(target + "/bin/java", {});
        else
            done({}, tr("Не удалось распаковать Java"));
    };
    connect(p, &QProcess::finished, this, [=](int code, QProcess::ExitStatus st) {
        finish(st == QProcess::NormalExit && code == 0);
    });
    connect(p, &QProcess::errorOccurred, this, [=](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            finish(false);
    });
    p->start("tar", {"-xzf", archive, "--strip-components=1", "-C", tmp});
}
