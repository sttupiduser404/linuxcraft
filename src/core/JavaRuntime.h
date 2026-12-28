#pragma once
#include "Http.h"

// Находит системную Java нужной версии или скачивает Eclipse Temurin в папку программы.
class JavaRuntime : public QObject {
    Q_OBJECT
public:
    using ReadyCallback = std::function<void(const QString &javaPath, const QString &error)>;
    explicit JavaRuntime(QObject *parent = nullptr);

    void ensure(int major, Http::ProgressCallback progress, ReadyCallback done);
    static int parseMajor(const QString &versionOutput);

private:
    void checkSystem(std::function<void(int major, const QString &path)> done);
    void install(int major, Http::ProgressCallback progress, ReadyCallback done);
    void extract(const QString &archive, const QString &target, ReadyCallback done);
    Http m_http;
};
