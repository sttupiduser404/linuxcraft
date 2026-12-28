#pragma once
#include <QDialog>
#include <QUrl>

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
    static bool hasWebView();

private:
    void openExternally(const QString &why);
    QUrl m_url;
    QLabel *m_note;
    QLabel *m_host;
};
