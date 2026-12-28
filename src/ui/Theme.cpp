#include "Theme.h"
#include <QApplication>
#include <QIcon>
#include <QLabel>
#include <QPalette>
#include <QPushButton>
#include <QStyle>
#include <QStyleFactory>

// Цвета взяты с иконки: земля для фона, трава для действий.
static const char *kQss = R"(
* { font-size: 14px; }
QWidget { background: #1f1a16; color: #f1e9dc; }
QLabel, QCheckBox { background: transparent; }
QLabel[role="title"] { font-size: 22px; font-weight: 600; }
QLabel[role="heading"] { font-size: 16px; font-weight: 600; }
QLabel[role="strong"] { font-weight: 600; }
QLabel[role="muted"] { color: #b3a590; }
QLabel[role="warn"] { color: #f0b45a; }
QLabel[role="address"] { font-size: 20px; font-weight: 600; color: #9ad05f; }
QLabel[state="on"] { color: #9ad05f; }
QLabel[state="busy"] { color: #f0b45a; }
QLabel[state="off"] { color: #b3a590; }

#sidebar, #sidebar QListWidget { background: #28211b; border: none; }
QListWidget { outline: 0; }
QListWidget::item { padding: 10px 12px; border-radius: 6px; margin: 1px 0; }
QListWidget::item:hover { background: #332a22; }
QListWidget::item:selected { background: #433629; color: #f1e9dc; }

#card { background: #28211b; border: 1px solid #3a3028; border-radius: 8px; }
QPushButton { background: #3a2f26; border: 1px solid #54453a; border-radius: 6px; padding: 7px 14px; }
QPushButton:hover { background: #47392e; }
QPushButton:pressed { background: #33291f; }
QPushButton:checked { background: #4d3f31; border-color: #7fbf45; }
QPushButton:focus { border-color: #9ad05f; }
QPushButton:disabled { color: #837665; background: #2a231d; border-color: #3a3028; }
QPushButton[kind="primary"] { background: #5d9632; border-color: #6dab3d; color: #ffffff; font-weight: 600; }
QPushButton[kind="primary"]:hover { background: #69a63a; }
QPushButton[kind="primary"]:focus { border-color: #ffffff; }
QPushButton[kind="primary"]:disabled { background: #34402a; border-color: #3f4d33; color: #9aa38f; }
QPushButton[kind="danger"] { color: #ff9b84; }

QLineEdit, QSpinBox, QComboBox, QPlainTextEdit, QTableWidget {
  background: #17130f; border: 1px solid #4a3d32; border-radius: 6px; selection-background-color: #5d9632; }
QLineEdit, QSpinBox, QComboBox { padding: 6px 8px; min-height: 20px; }
QLineEdit:focus, QSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border-color: #9ad05f; }
QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled, QCheckBox:disabled { color: #837665; }
QCheckBox { spacing: 9px; }
QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #8a7762; border-radius: 4px; background: #17130f; }
QCheckBox::indicator:hover, QCheckBox::indicator:focus { border-color: #9ad05f; }
QCheckBox::indicator:checked { background: #5d9632; border-color: #6dab3d; image: url(:/ui/check.png); }
QCheckBox::indicator:indeterminate { background: #3a2f26; image: url(:/ui/dash.png); }
QCheckBox::indicator:disabled { border-color: #54453a; }
QComboBox::drop-down { border: none; width: 28px; }
QComboBox::down-arrow { image: url(:/ui/down.png); width: 12px; height: 12px; }
QSpinBox { padding-right: 30px; }
QSpinBox::up-button, QSpinBox::down-button { subcontrol-origin: border; width: 28px; border: none; background: transparent; }
QSpinBox::up-button { subcontrol-position: top right; margin-top: 2px; }
QSpinBox::down-button { subcontrol-position: bottom right; margin-bottom: 2px; }
QSpinBox::up-button:hover, QSpinBox::down-button:hover { background: #3a2f26; }
QSpinBox::up-arrow { image: url(:/ui/up.png); width: 12px; height: 12px; }
QSpinBox::down-arrow { image: url(:/ui/down.png); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: #28211b; border: 1px solid #54453a; selection-background-color: #433629; }
QPlainTextEdit#console { font-family: "JetBrains Mono", "DejaVu Sans Mono", monospace; font-size: 13px; }
QHeaderView::section { background: #28211b; border: none; padding: 6px; color: #b3a590; }
QTableWidget { gridline-color: #332a22; }

QTabWidget::pane { border: none; }
QTabBar::tab { background: transparent; padding: 9px 16px; color: #b3a590; border-bottom: 2px solid transparent; }
QTabBar::tab:selected { color: #f1e9dc; border-bottom-color: #7fbf45; }
QTabBar::tab:hover { color: #f1e9dc; }
QTabBar::tab:focus { color: #9ad05f; }

QScrollArea { border: none; }
QScrollBar:vertical { background: transparent; width: 10px; }
QScrollBar::handle:vertical { background: #54453a; border-radius: 5px; min-height: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
QScrollBar:horizontal { background: transparent; height: 10px; }
QScrollBar::handle:horizontal { background: #54453a; border-radius: 5px; min-width: 30px; }
QProgressBar { background: #17130f; border: 1px solid #4a3d32; border-radius: 6px; height: 14px; text-align: center; font-size: 11px; }
QProgressBar::chunk { background: #5d9632; border-radius: 5px; }
QToolTip { background: #28211b; color: #f1e9dc; border: 1px solid #54453a; }
)";

void Theme::apply(QApplication &app)
{
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    p.setColor(QPalette::Window, QColor("#1f1a16"));
    p.setColor(QPalette::WindowText, QColor("#f1e9dc"));
    p.setColor(QPalette::Base, QColor("#17130f"));
    p.setColor(QPalette::AlternateBase, QColor("#28211b"));
    p.setColor(QPalette::Text, QColor("#f1e9dc"));
    p.setColor(QPalette::PlaceholderText, QColor("#938672"));
    p.setColor(QPalette::Button, QColor("#3a2f26"));
    p.setColor(QPalette::ButtonText, QColor("#f1e9dc"));
    p.setColor(QPalette::Highlight, QColor("#5d9632"));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, QColor("#9ad05f"));
    app.setPalette(p);
    app.setStyleSheet(kQss);
    QIcon icon;
    for (int s : {16, 32, 48, 128, 256})
        icon.addFile(QString(":/%1x%1/linuxcraft.png").arg(s), QSize(s, s));
    app.setWindowIcon(icon);
}

QPushButton *Theme::button(const QString &text, const char *kind, QWidget *parent)
{
    auto *b = new QPushButton(text, parent);
    b->setCursor(Qt::PointingHandCursor);
    if (kind)
        b->setProperty("kind", kind);
    return b;
}

QLabel *Theme::label(const QString &text, const char *role, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setProperty("role", role);
    return l;
}

void Theme::restyle(QWidget *w, const char *property, const char *value)
{
    w->setProperty(property, value);
    w->style()->unpolish(w);
    w->style()->polish(w);
}
