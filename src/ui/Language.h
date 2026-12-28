#pragma once
#include <QHash>
#include <QString>
#include <QTranslator>

// Исходные строки в коде русские, английские лежат в i18n/en.json.
class JsonTranslator : public QTranslator {
public:
    explicit JsonTranslator(QObject *parent = nullptr);
    QString translate(const char *context, const char *source, const char *disambiguation, int n) const override;
    bool isEmpty() const override { return m_map.isEmpty(); }

private:
    QHash<QByteArray, QString> m_map;
};

namespace Language {
QString current();                   // "ru" или "en"
void choose(const QString &code);    // запоминает выбор и сразу применяет к новым окнам
void apply();
}
