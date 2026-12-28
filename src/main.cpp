#include "core/ServerStore.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include <QApplication>
#include <QLocale>
#include <QLockFile>
#include <QMessageBox>
#include <QTranslator>
#include <QLibraryInfo>

int main(int argc, char **argv)
{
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
