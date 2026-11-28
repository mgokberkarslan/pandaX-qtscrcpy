// pandaX: big-screen view. See bigview.h.
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QToolButton>
#include <QVBoxLayout>

#include "actionmenu.h"
#include "bigview.h"
#include "devicetile.h"
#include "pxstyle.h"

namespace {
constexpr int kMargin = 16;
constexpr int kMaxPhoneWidth = 460;
} // namespace

BigView::BigView(QWidget *parent) : QFrame(parent)
{
    setObjectName("bigView");
    setStyleSheet("QWidget { background: transparent; }"
                  "#bigView { background: #171A1F; border: 1px solid #323843; border-radius: 18px; }"
                  "QToolButton { background: transparent; border: none; border-radius: 6px; }"
                  "QToolButton:hover { background: #262B33; }"
                  "QToolButton#navBtn { background: #23272E; border: none; border-radius: 9px; min-width: 40px; min-height: 32px; }"
                  "QToolButton#navBtn:hover { background: #2C323A; }");

    // Dark layer over the grid; clicking it closes the big view.
    m_dim = new QWidget(parent);
    m_dim->setObjectName("bigViewDim");
    m_dim->setStyleSheet("#bigViewDim { background: rgba(8, 10, 12, 160); }");
    m_dim->setAttribute(Qt::WA_StyledBackground);
    m_dim->installEventFilter(this);
    m_dim->hide();
    parent->installEventFilter(this);

    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(14, 12, 6, 12);
    row->setSpacing(10);

    auto *left = new QVBoxLayout();
    left->setSpacing(8);

    // Header: drag handle, number, name, connection, close.
    m_header = new QWidget(this);
    m_header->setCursor(Qt::OpenHandCursor);
    m_header->installEventFilter(this);
    auto *hl = new QHBoxLayout(m_header);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->setSpacing(8);
    auto *grip = new QLabel(m_header);
    grip->setPixmap(px::icon(px::fa::Drag, 14, QColor("#5D646F")).pixmap(14, 14));
    m_num = new QLabel(m_header);
    m_num->setStyleSheet("color: #A1A8B3; font-size: 12px;");
    m_name = new QLabel(m_header);
    m_name->setStyleSheet("color: #9DBBFF; font-weight: 600; font-size: 15px;");
    m_conn = new QLabel(m_header);
    m_conn->setStyleSheet("color: #8C939E; font-size: 11px;");
    auto *close = new QToolButton(m_header);
    close->setAutoRaise(true);
    close->setIcon(px::icon(px::fa::Times, 14, QColor("#C6CBD2")));
    close->setToolTip(tr("Büyük ekranı kapat"));
    connect(close, &QToolButton::clicked, this, &BigView::closeView);
    hl->addWidget(grip);
    hl->addWidget(m_num);
    hl->addWidget(m_name);
    hl->addWidget(m_conn);
    hl->addStretch(1);
    hl->addWidget(close);
    left->addWidget(m_header);

    m_phoneHost = new QWidget(this);
    left->addWidget(m_phoneHost, 0, Qt::AlignHCenter);

    // Phone keys under the screen + where touches go.
    auto *nav = new QHBoxLayout();
    nav->setSpacing(6);
    const QList<QPair<QString, QPair<ushort, QString>>> keys = {
        {"appSwitch", {px::fa::Recents, tr("Son uygulamalar")}},
        {"home", {px::fa::Home, tr("Ana ekran")}},
        {"back", {px::fa::Back, tr("Geri")}},
    };
    for (const auto &k : keys) {
        auto *b = new QToolButton(this);
        b->setObjectName("navBtn");
        b->setIcon(px::icon(k.second.first, 15, QColor(px::kText)));
        b->setToolTip(k.second.second);
        b->setFocusPolicy(Qt::NoFocus);
        const QString id = k.first;
        connect(b, &QToolButton::clicked, this, [this, id]() { emit actionTriggered(id); });
        nav->addWidget(b);
    }
    nav->addStretch(1);
    m_syncText = new QLabel(this);
    m_syncText->setStyleSheet("color: #8FD3A8; font-size: 11px;");
    nav->addWidget(m_syncText);
    left->addLayout(nav);
    row->addLayout(left);

    auto *line = new QFrame(this);
    line->setFixedWidth(1);
    line->setStyleSheet("background: #2A2F37;");
    row->addWidget(line);

    m_menu = new ActionMenu(ActionMenu::Mode::Docked, this);
    connect(m_menu, &ActionMenu::actionTriggered, this, &BigView::actionTriggered);
    connect(m_menu, &ActionMenu::textSubmitted, this, &BigView::textSubmitted);
    row->addWidget(m_menu);

    hide();
}

QString BigView::serial() const
{
    return m_tile ? m_tile->serial() : QString();
}

void BigView::open(DeviceTile *gridTile, int selectedOthers)
{
    if (!gridTile) {
        return;
    }
    if (m_tile) {
        m_tile->deleteLater();
    }
    m_tile = new DeviceTile(gridTile->serial(), m_phoneHost);
    m_tile->makeBigViewOf(gridTile);
    connect(m_tile, &DeviceTile::navigateRequested, this, &BigView::navigateRequested);
    connect(m_tile, &DeviceTile::frameSizeChanged, this, &BigView::refit);
    if (auto dev = qsc::IDeviceManage::getInstance().getDevice(gridTile->serial())) {
        dev->registerDeviceObserver(m_tile);
    }
    m_num->setText(gridTile->numberText());
    m_name->setText(gridTile->displayName());
    m_conn->setText(gridTile->connectionType());
    m_menu->setTargets(QString(), QString(), true);
    setSelectedOthers(selectedOthers);

    m_dim->show();
    m_dim->raise();
    show();
    raise();
    m_tile->show();
    refit();
    m_tile->setFocus();
}

void BigView::setSelectedOthers(int count)
{
    m_syncText->setText(count > 0 ? tr("Dokunuşlar seçili +%1 telefona da gider").arg(count) : tr("Sadece bu telefon"));
}

void BigView::closeView()
{
    if (isHidden()) {
        return;
    }
    if (m_tile) {
        m_tile->deleteLater(); // deregisters itself from the device
        m_tile = nullptr;
    }
    hide();
    m_dim->hide();
    m_userMoved = false;
    emit closed();
}

void BigView::refit()
{
    if (!m_tile || !parentWidget()) {
        return;
    }
    const QSize area = parentWidget()->size();
    m_dim->setGeometry(QRect(QPoint(0, 0), area));
    // Height left for the phone after header, key row and margins.
    const int chrome = 12 + 12 + m_header->sizeHint().height() + 8 + 34 + 8 + 2 * kMargin;
    m_tile->fitInto(QSize(kMaxPhoneWidth, qMax(200, area.height() - chrome)));
    m_phoneHost->setFixedSize(m_tile->size());
    m_tile->move(0, 0);
    // The frame is not in a layout: recompute its own layout before sizing it,
    // otherwise it keeps the old (smaller) size and the phone slides under the keys.
    layout()->invalidate();
    layout()->activate();
    resize(layout()->sizeHint().expandedTo(layout()->minimumSize()));
    place();
}

void BigView::place()
{
    const QSize area = parentWidget()->size();
    QPoint p = pos();
    if (!m_userMoved) {
        p = QPoint((area.width() - width()) / 2, kMargin);
    }
    p.setX(qBound(0, p.x(), qMax(0, area.width() - width())));
    p.setY(qBound(0, p.y(), qMax(0, area.height() - height())));
    move(p);
}

bool BigView::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget() && event->type() == QEvent::Resize && isOpen()) {
        refit();
    } else if (watched == m_dim && event->type() == QEvent::MouseButtonPress) {
        closeView();
        return true;
    } else if (watched == m_header) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (event->type() == QEvent::MouseButtonPress && me->button() == Qt::LeftButton) {
            m_dragging = true;
            m_dragOffset = me->globalPos() - pos();
            m_header->setCursor(Qt::ClosedHandCursor);
            return true;
        }
        if (event->type() == QEvent::MouseMove && m_dragging) {
            m_userMoved = true;
            move(me->globalPos() - m_dragOffset);
            place();
            return true;
        }
        if (event->type() == QEvent::MouseButtonRelease && m_dragging) {
            m_dragging = false;
            m_header->setCursor(Qt::OpenHandCursor);
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}
