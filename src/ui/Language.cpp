#include "Language.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QLocale>
#include <QSettings>
#include <QStandardPaths>

JsonTranslator::JsonTranslator(QObject *parent) : QTranslator(parent)
{
    QFile f(":/i18n/en.json");
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    for (auto it = o.begin(); it != o.end(); ++it)
        m_map.insert(it.key().toUtf8(), it.value().toString());
}

QString JsonTranslator::translate(const char *, const char *source, const char *, int) const
{
    return m_map.value(QByteArray::fromRawData(source, qsizetype(qstrlen(source))));
}

// Не в папке данных: её появление раньше времени помешало бы переносу со старого имени.
static QString settingsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/linuxcraft/settings.ini";
}

QString Language::current()
{
    const QString saved = QSettings(settingsFile(), QSettings::IniFormat).value("language").toString();
    if (saved == "ru" || saved == "en")
        return saved;
    switch (QLocale::system().language()) {
    case QLocale::Russian: case QLocale::Belarusian: case QLocale::Ukrainian: case QLocale::Kazakh:
        return "ru";
    default:
        return "en";
    }
}

void Language::choose(const QString &code)
{
    QSettings(settingsFile(), QSettings::IniFormat).setValue("language", code);
    apply();
}

void Language::apply()
{
    static QTranslator *own = nullptr, *qt = nullptr;
    for (QTranslator **t : {&own, &qt}) {
        if (*t)
            QCoreApplication::removeTranslator(*t);
        delete *t;
        *t = nullptr;
    }
    const bool ru = current() == "ru";
    QLocale::setDefault(ru ? QLocale(QLocale::Russian) : QLocale(QLocale::English));
    if (ru) { // кнопки «Да» и «Отмена» в стандартных окнах
        qt = new QTranslator(qApp);
        if (qt->load("qtbase_ru", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
            QCoreApplication::installTranslator(qt);
    } else {
        own = new JsonTranslator(qApp);
        QCoreApplication::installTranslator(own);
    }
}
