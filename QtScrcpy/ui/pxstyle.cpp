// pandaX: shared look and icon helper. See pxstyle.h.
#include <QFont>
#include <QFontDatabase>
#include <QPainter>
#include <QPixmap>

#include "pxstyle.h"

namespace px {

QString iconFamily()
{
    static QString family;
    if (family.isEmpty()) {
        const int id = QFontDatabase::addApplicationFont(":/font/fontawesome-webfont.ttf");
        const QStringList fams = QFontDatabase::applicationFontFamilies(id);
        family = fams.isEmpty() ? QStringLiteral("FontAwesome") : fams.first();
    }
    return family;
}

QIcon icon(ushort glyph, int px, const QColor &color)
{
    QIcon out;
    // Draw at 1x and 2x so the icon stays sharp on high-DPI screens.
    for (int scale : {1, 2}) {
        QPixmap pm(px * scale, px * scale);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::TextAntialiasing);
        QFont f(iconFamily());
        f.setPixelSize(qRound(px * scale * 0.86));
        p.setFont(f);
        p.setPen(color);
        p.drawText(pm.rect(), Qt::AlignCenter, QString(QChar(glyph)));
        p.end();
        pm.setDevicePixelRatio(scale);
        out.addPixmap(pm);
    }
    return out;
}

QString windowStyleSheet()
{
    // Overrides the app-wide QtScrcpy theme (psblack) inside the grid window.
    return QStringLiteral(R"(
QWidget { color: #E6E8EB; font-family: "Segoe UI", Inter, sans-serif; font-size: 13px; }
QMainWindow, #root, #content { background: #0F1114; }
QLabel { background: transparent; border: none; padding: 0; }
QToolTip { background: #1C2026; color: #E6E8EB; border: 1px solid #323843; padding: 4px 6px; }

/* rail */
#rail { background: #14171B; border-right: 1px solid #23282F; }
#logo { background: #3B6FE0; color: #FFFFFF; border-radius: 12px; font-weight: 700; font-size: 15px; }
QToolButton#railBtn { border: none; border-radius: 10px; background: transparent; color: #A1A8B3;
    font-size: 11px; padding: 6px 0; }
QToolButton#railBtn:hover { background: #1C2128; }
QToolButton#railBtn:checked { background: #23334F; color: #BFD3FF; }

/* top bar */
#topBar { background: #14171B; border-bottom: 1px solid #23282F; }
#pageTitle { font-size: 17px; font-weight: 600; }
#chip { background: #1E232A; color: #A1A8B3; border-radius: 11px; padding: 3px 10px; }
#segment { background: #1A1E23; border: 1px solid #262B32; border-radius: 10px; }
#segment QToolButton { border: none; border-radius: 7px; padding: 4px 12px; color: #A1A8B3; background: transparent; font-size: 12px; }
#segment QToolButton:checked { background: #2C323A; color: #FFFFFF; }
#zoomBox { background: #1A1E23; border: 1px solid #262B32; border-radius: 10px; }
#zoomBox QToolButton { border: none; border-radius: 7px; color: #C6CBD2; background: transparent; font-size: 15px; min-width: 24px; }
#zoomBox QToolButton:hover { background: #262B33; }

/* inputs and buttons */
QLineEdit { background: #1A1E23; border: 1px solid #262B32; border-radius: 9px; padding: 6px 10px; color: #E6E8EB;
    selection-background-color: #3B6FE0; }
QLineEdit:focus { border-color: #3B6FE0; }
QPushButton { background: #22272E; border: 1px solid #2C323A; border-radius: 9px; padding: 6px 12px; color: #E6E8EB; }
QPushButton:hover { background: #2A3038; }
QPushButton:pressed { background: #1C2026; }
QPushButton:disabled { color: #6B727C; background: #1A1E23; }
QPushButton#accentBtn { background: #3B6FE0; border: none; color: #FFFFFF; font-weight: 600; padding: 7px 14px; }
QPushButton#accentBtn:hover { background: #4A7BEA; }
QPushButton#ghostBtn { background: transparent; border: none; color: #A1A8B3; }
QComboBox { background: #1A1E23; border: 1px solid #2C323A; border-radius: 8px; padding: 5px 10px; color: #E6E8EB; }
QComboBox QAbstractItemView { background: #1C2026; border: 1px solid #323843; color: #E6E8EB;
    selection-background-color: #23334F; outline: none; }
QSpinBox, QDoubleSpinBox, QTimeEdit, QDateTimeEdit { background: #1A1E23; border: 1px solid #2C323A; border-radius: 8px;
    padding: 4px 8px; color: #E6E8EB; }
QCheckBox { spacing: 8px; background: transparent; }

/* lists and tables in the drawer */
QListWidget, QTableWidget { background: #14171B; border: 1px solid #262B32; border-radius: 10px; color: #E6E8EB;
    outline: none; gridline-color: #23282F; }
QListWidget::item { padding: 7px 8px; border-radius: 7px; }
QListWidget::item:selected, QTableWidget::item:selected { background: #23334F; color: #FFFFFF; }
QHeaderView::section { background: #1A1E23; color: #A1A8B3; border: none; border-bottom: 1px solid #262B32; padding: 5px 6px; }
QTabWidget::pane { border: none; }
QTabBar::tab { background: transparent; color: #A1A8B3; padding: 7px 12px; border: none; border-bottom: 2px solid transparent; }
QTabBar::tab:selected { color: #FFFFFF; border-bottom-color: #3B6FE0; }
QGroupBox { border: 1px solid #262B32; border-radius: 10px; margin-top: 14px; padding: 10px 8px 8px 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; color: #8C939E; font-size: 11px; }

/* drawer */
#drawer { background: #14171B; border-left: 1px solid #23282F; }
#drawerTitle { font-size: 15px; font-weight: 600; }
#sectionLabel { color: #8C939E; font-size: 11px; letter-spacing: 0.5px; }
#hint { color: #A1A8B3; }

/* scroll bars */
QScrollArea { background: #0F1114; border: none; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: #2C323A; border-radius: 4px; min-height: 40px; }
QScrollBar::handle:vertical:hover { background: #3A414B; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

/* footer */
QStatusBar { background: #14171B; border-top: 1px solid #23282F; color: #8C939E; font-size: 11px; }
QStatusBar QLabel { color: #8C939E; font-size: 11px; padding: 0 8px; }
QStatusBar::item { border: none; }
)");
}

} // namespace px
