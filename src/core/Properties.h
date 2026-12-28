#pragma once
#include <QList>
#include <QString>
#include <QStringList>

// server.properties с сохранением порядка, комментариев и неизвестных ключей.
class Properties {
public:
    static Properties parse(const QByteArray &data);
    static Properties load(const QString &path);
    bool save(const QString &path, QString *error = nullptr) const;
    QByteArray serialize() const;

    bool contains(const QString &key) const;
    QString value(const QString &key, const QString &def = {}) const;
    void set(const QString &key, const QString &value);
    void remove(const QString &key);
    QStringList keys() const;

private:
    struct Line {
        QString key;     // пусто у комментариев и пустых строк
        QString value;
        QByteArray raw;  // исходный текст комментария
    };
    QList<Line> m_lines;
};
