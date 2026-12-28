#include "Properties.h"
#include <QFile>
#include <QSaveFile>

namespace {
QString unescape(const QString &s)
{
    QString out;
    out.reserve(s.size());
    for (qsizetype i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 >= s.size()) {
            if (s[i] != '\\')
                out += s[i];
            continue;
        }
        const QChar c = s[++i];
        if (c == 'n') out += '\n';
        else if (c == 't') out += '\t';
        else if (c == 'r') out += '\r';
        else if (c == 'f') out += '\f';
        else if (c == 'u' && i + 4 < s.size()) {
            bool ok = false;
            const ushort code = s.mid(i + 1, 4).toUShort(&ok, 16);
            if (ok) {
                out += QChar(code);
                i += 4;
            } else {
                out += c;
            }
        } else out += c;
    }
    return out;
}

QByteArray escape(const QString &s, bool isKey)
{
    QByteArray out;
    bool leading = true;
    for (const QChar ch : s) {
        const ushort c = ch.unicode();
        switch (c) {
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\f': out += "\\f"; break;
        case ' ': out += (isKey || leading) ? "\\ " : " "; break;
        case '=': case ':': case '#': case '!':
            out += '\\';
            out += char(c);
            break;
        default:
            // \uXXXX одинаково читают и старые версии (Latin-1), и новые (UTF-8).
            if (c < 0x20 || c > 0x7e)
                out += "\\u" + QByteArray::number(c, 16).rightJustified(4, '0');
            else
                out += char(c);
        }
        leading = leading && c == ' ';
    }
    return out;
}

bool endsWithContinuation(const QString &line)
{
    int n = 0;
    for (qsizetype i = line.size() - 1; i >= 0 && line[i] == '\\'; --i)
        ++n;
    return n % 2 == 1;
}
QString trimLeft(const QString &s)
{
    qsizetype i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\f'))
        ++i;
    return s.mid(i);
}
}

Properties Properties::parse(const QByteArray &data)
{
    Properties p;
    QString text = QString::fromUtf8(data);
    if (text.contains(QChar::ReplacementCharacter))
        text = QString::fromLatin1(data);
    text.replace("\r\n", "\n");
    QStringList lines = text.split('\n');
    if (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();

    for (qsizetype i = 0; i < lines.size(); ++i) {
        QString line = trimLeft(lines[i]);
        if (line.isEmpty() || line[0] == '#' || line[0] == '!') {
            p.m_lines.append({{}, {}, lines[i].toUtf8()});
            continue;
        }
        while (endsWithContinuation(line) && i + 1 < lines.size()) {
            line.chop(1);
            line += trimLeft(lines[++i]);
        }
        qsizetype k = 0;
        for (; k < line.size(); ++k) {
            if (line[k] == '\\') { ++k; continue; }
            if (line[k] == '=' || line[k] == ':' || line[k] == ' ' || line[k] == '\t')
                break;
        }
        const QString key = unescape(line.left(k));
        QString rest = trimLeft(line.mid(k));
        if (!rest.isEmpty() && (rest[0] == '=' || rest[0] == ':'))
            rest = trimLeft(rest.mid(1));
        if (!key.isEmpty())
            p.set(key, unescape(rest));
    }
    return p;
}

Properties Properties::load(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? parse(f.readAll()) : Properties();
}

QByteArray Properties::serialize() const
{
    QByteArray out;
    for (const Line &l : m_lines)
        out += (l.key.isEmpty() ? l.raw : escape(l.key, true) + '=' + escape(l.value, false)) + '\n';
    return out;
}

bool Properties::save(const QString &path, QString *error) const
{
    QSaveFile f(path);
    const QByteArray data = serialize();
    if (f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit())
        return true;
    if (error)
        *error = f.errorString();
    return false;
}

bool Properties::contains(const QString &key) const
{
    for (const Line &l : m_lines)
        if (l.key == key)
            return true;
    return false;
}

QString Properties::value(const QString &key, const QString &def) const
{
    for (const Line &l : m_lines)
        if (l.key == key)
            return l.value;
    return def;
}

void Properties::set(const QString &key, const QString &value)
{
    for (Line &l : m_lines) {
        if (l.key == key) {
            l.value = value;
            return;
        }
    }
    m_lines.append({key, value, {}});
}

void Properties::remove(const QString &key)
{
    m_lines.removeIf([&](const Line &l) { return l.key == key; });
}

QStringList Properties::keys() const
{
    QStringList out;
    for (const Line &l : m_lines)
        if (!l.key.isEmpty())
            out << l.key;
    return out;
}
