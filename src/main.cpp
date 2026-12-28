#include "core/ServerStore.h"
#include "ui/LoginWindow.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include <QApplication>
#include <QLocale>
#include <QLockFile>
#include <QMessageBox>
#include <QSslSocket>
#include <QTextStream>
#include <QTimer>
#include <QTranslator>
#include <cstdio>
#include <QLibraryInfo>

// linuxcraft --check: что работает в этой системе. Вывод удобно приложить к сообщению об ошибке.
static int check(QApplication &app)
{
    QTextStream out(stdout);
    const bool tls = QSslSocket::supportsSsl();
    out << "LinuxCraft " LINUXCRAFT_VERSION "\nQt " << qVersion() << ", " << app.platformName() << "\n"
        << "TLS: " << (tls ? QSslSocket::sslLibraryVersionString() : "нет") << "\n" << Qt::flush;
    MainWindow w;
    w.show();
    if (!LoginWindow::hasWebView()) {
        out << "Вход: в обычном браузере\n" << Qt::flush;
        return tls ? 0 : 1;
    }
    QTimer::singleShot(30000, &app, [&] { app.exit(2); });
    LoginWindow::probe([&](bool ok) { app.exit(ok ? 0 : 2); });
    const int code = app.exec();
    out << "Вход: встроенное окно " << (code ? "не работает" : "работает") << "\n" << Qt::flush;
    return code ? code : tls ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !qstrcmp(argv[1], "--version")) {
        puts("LinuxCraft " LINUXCRAFT_VERSION);
        return 0;
    }
    QApplication app(argc, argv);
    app.setApplicationName("linuxcraft");
    app.setApplicationDisplayName("LinuxCraft");
    app.setApplicationVersion(LINUXCRAFT_VERSION);
    app.setDesktopFileName("linuxcraft");
    QLocale::setDefault(QLocale(QLocale::Russian));
    QTranslator qt; // кнопки «Да», «Отмена» в стандартных окнах
    if (qt.load("qtbase_ru", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&qt);
    Theme::apply(app);

    if (app.arguments().contains("--check"))
        return check(app);
    if (!Paths::migrateOldData()) {
        QMessageBox::information(nullptr, "LinuxCraft", QObject::tr("Закрой CubeDock и запусти LinuxCraft снова: он перенесёт твои серверы."));
        return 0;
    }
    // Две копии программы запустили бы один мир дважды и испортили его.
    QLockFile lock(Paths::data() + "/linuxcraft.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(100)) {
        QMessageBox::information(nullptr, "LinuxCraft", QObject::tr("LinuxCraft уже открыт."));
        return 0;
    }
    MainWindow w;
    w.show();
    return app.exec();
}
