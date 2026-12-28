#pragma once
#include <QDialog>
#include <QUrl>
#include <functional>

class QLabel;
class Playit;
class QWebEngineView;

// Вход в playit.gg внутри программы. Сеанс сайта хранится в профиле webview,
// поэтому в следующий раз входить заново не нужно.
class LoginWindow : public QDialog {
    Q_OBJECT
public:
    LoginWindow(Playit *playit, const QUrl &url, QWidget *parent = nullptr);
    static void forgetSession(); // стереть куки сайта
    // Можно ли открыть страницу внутри программы. Если система не даёт браузерному движку
    // песочницу, вход идёт в обычном браузере: без песочницы страницы не открываем.
    static bool hasWebView();
    // Диагностика: загружается ли страница во встроенном окне.
    static void probe(std::function<void(bool ok)> done);

private:
    void openExternally(const QString &why);
    QUrl m_url;
    QLabel *m_note;
    QLabel *m_host;
};
