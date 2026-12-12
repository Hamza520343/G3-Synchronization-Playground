// Shared colours and the dark style sheet for the whole GUI
#pragma once
#include <QtGlobal>
#include <QColor>

// Qt 5.12 (Ubuntu 20.04) has QString::SkipEmptyParts; Qt 5.14+ moved it to Qt::SkipEmptyParts
#if QT_VERSION < QT_VERSION_CHECK(5, 14, 0)
#define G3_SKIP_EMPTY QString::SkipEmptyParts
#else
#define G3_SKIP_EMPTY Qt::SkipEmptyParts
#endif
#include <QString>

namespace Theme {
inline QColor bg()       { return QColor("#0f172a"); }
inline QColor card()     { return QColor("#1e293b"); }
inline QColor card2()    { return QColor("#273449"); }
inline QColor border()   { return QColor("#334155"); }
inline QColor text()     { return QColor("#e2e8f0"); }
inline QColor muted()    { return QColor("#94a3b8"); }
inline QColor accent()   { return QColor("#38bdf8"); }
inline QColor blue()     { return QColor("#60a5fa"); }
inline QColor green()    { return QColor("#34d399"); }
inline QColor amber()    { return QColor("#fbbf24"); }
inline QColor red()      { return QColor("#f87171"); }
inline QColor purple()   { return QColor("#a78bfa"); }
inline QColor pink()     { return QColor("#f472b6"); }
inline QColor gray()     { return QColor("#64748b"); }
inline QColor series(int i) {
    static const char *c[] = {"#38bdf8", "#f472b6", "#34d399", "#fbbf24", "#a78bfa", "#fb923c", "#22d3ee", "#e879f9"};
    return QColor(c[((i % 8) + 8) % 8]);
}

inline QString styleSheet() {
    return R"(
* { font-family: "Segoe UI", "Inter", "Ubuntu", "Noto Sans", sans-serif; font-size: 10pt; color: #e2e8f0; }
QMainWindow, QDialog, QWidget#central { background: #0f172a; }
QToolTip { background: #1e293b; color: #e2e8f0; border: 1px solid #38bdf8; padding: 4px; }
QTabWidget::pane { border: 1px solid #334155; border-radius: 10px; top: -1px; background: #111c33; }
QTabBar::tab { background: #1e293b; color: #94a3b8; padding: 9px 18px; margin-right: 4px;
               border-top-left-radius: 9px; border-top-right-radius: 9px; font-weight: 600; }
QTabBar::tab:selected { background: #111c33; color: #38bdf8; border: 1px solid #334155; border-bottom: 2px solid #38bdf8; }
QTabBar::tab:hover:!selected { color: #e2e8f0; }
QGroupBox { background: #1e293b; border: 1px solid #334155; border-radius: 10px; margin-top: 18px; padding: 10px 8px 8px 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 6px; color: #38bdf8; font-weight: 700; }
QPushButton { background: #273449; border: 1px solid #3b4a63; border-radius: 8px; padding: 7px 14px; font-weight: 600; }
QPushButton:hover { background: #31425e; border-color: #38bdf8; }
QPushButton:pressed { background: #1b2638; }
QPushButton:disabled { color: #5b6b82; border-color: #2a374b; }
QPushButton[kind="primary"] { background: #0284c7; border-color: #0ea5e9; color: white; }
QPushButton[kind="primary"]:hover { background: #0ea5e9; }
QPushButton[kind="danger"] { background: #7f1d1d; border-color: #b91c1c; color: #fee2e2; }
QPushButton[kind="danger"]:hover { background: #991b1b; }
QPushButton[kind="warn"] { background: #78350f; border-color: #b45309; color: #fef3c7; }
QPushButton[kind="warn"]:hover { background: #92400e; }
QPushButton[kind="ok"] { background: #065f46; border-color: #059669; color: #d1fae5; }
QPushButton[kind="ok"]:hover { background: #047857; }
QSpinBox, QDoubleSpinBox, QComboBox, QLineEdit { background: #0f172a; border: 1px solid #3b4a63; border-radius: 6px; padding: 4px 6px; }
QComboBox QAbstractItemView { background: #1e293b; selection-background-color: #0369a1; }
QPlainTextEdit, QTextEdit, QListWidget { background: #0b1222; border: 1px solid #334155; border-radius: 8px;
    font-family: "Cascadia Mono", "DejaVu Sans Mono", monospace; font-size: 9pt; }
QTableWidget { background: #0b1222; border: 1px solid #334155; border-radius: 8px; gridline-color: #1e293b; }
QHeaderView::section { background: #1e293b; color: #94a3b8; border: none; padding: 5px; font-weight: 700; }
QTableWidget::item { padding: 3px; }
QProgressBar { background: #0b1222; border: 1px solid #334155; border-radius: 8px; text-align: center; height: 22px; font-weight: 700; }
QProgressBar::chunk { border-radius: 7px; background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0ea5e9, stop:1 #34d399); }
QRadioButton, QCheckBox { spacing: 6px; }
QStatusBar { background: #0b1222; color: #94a3b8; }
QSplitter::handle { background: #1e293b; }
QScrollBar:vertical { background: #0f172a; width: 10px; }
QScrollBar::handle:vertical { background: #334155; border-radius: 5px; min-height: 24px; }
QLabel[kind="banner-red"] { background: #7f1d1d; border: 1px solid #ef4444; border-radius: 8px; padding: 8px; font-weight: 700; color: #fee2e2; }
QLabel[kind="banner-amber"] { background: #78350f; border: 1px solid #f59e0b; border-radius: 8px; padding: 8px; font-weight: 700; color: #fef3c7; }
QLabel[kind="banner-green"] { background: #064e3b; border: 1px solid #10b981; border-radius: 8px; padding: 8px; font-weight: 700; color: #d1fae5; }
QLabel[kind="stat"] { background: #0b1222; border: 1px solid #334155; border-radius: 8px; padding: 6px 10px; }
)";
}
}
