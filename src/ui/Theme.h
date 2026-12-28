#pragma once
class QApplication;
class QPushButton;
class QLabel;
class QString;
class QWidget;
namespace Theme {
void apply(QApplication &app);
QPushButton *button(const QString &text, const char *kind = nullptr, QWidget *parent = nullptr); // "primary", "danger"
QLabel *label(const QString &text, const char *role, QWidget *parent = nullptr);                 // "title", "muted", "warn"
void restyle(QWidget *w, const char *property, const char *value);
}
