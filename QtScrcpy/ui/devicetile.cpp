// pandaX: grid tile showing one phone's live screen inside GridWindow.
// New file (not part of upstream QtScrcpy). Event forwarding follows
// VideoForm (ui/videoform.cpp) so behavior matches the original window.
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QTimer>

#include "devicetile.h"
#include "pxlog.h"
#include "pxstyle.h"
#include "qyuvopenglwidget.h"
#include "../groupcontroller/inputsync.h"

namespace {
constexpr int kHeaderH = 22;
constexpr int kHeaderGap = 6;
constexpr int kRing = 3;   // selection glow thickness
constexpr int kBorder = 3; // screen border + inner padding
// Typical phone portrait ratio until the first frame tells us the real one.
constexpr float kDefaultRatio = 9.0f / 19.5f;
} // namespace

DeviceTile::DeviceTile(const QString &serial, QWidget *parent)
    : QFrame(parent), m_serial(serial)
{
    setObjectName("deviceTile");
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    // The app-wide QtScrcpy theme paints every QWidget grey; tiles are see-through
    // except for the ring and screen, which set their own (more specific) rules.
    setStyleSheet("QWidget { background: transparent; border: none; }");

    // Name row above the screen: number · name · status dot · connection.
    m_header = new QWidget(this);
    auto *hl = new QHBoxLayout(m_header);
    hl->setContentsMargins(2, 0, 2, 0);
    hl->setSpacing(6);
    m_num = new QLabel(m_header);
    m_num->setStyleSheet("color: #A1A8B3; font-size: 11px;");
    m_name = new QLabel(serial, m_header);
    m_name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_dot = new QLabel(m_header);
    m_dot->setFixedSize(7, 7);
    m_conn = new QLabel(connectionType(), m_header);
    m_conn->setStyleSheet("color: #8C939E; font-size: 10px;");
    hl->addWidget(m_num);
    hl->addWidget(m_name, 1);
    hl->addWidget(m_dot);
    hl->addWidget(m_conn);

    m_ring = new QFrame(this);
    m_ring->setObjectName("tileRing");
    m_screen = new QFrame(m_ring);
    m_screen->setObjectName("tileScreen");

    m_video = new QYUVOpenGLWidget(m_screen);
    m_video->installEventFilter(this);
    m_video->hide();

    // Placeholder picture for a big view until its first own frame arrives.
    m_snapshot = new QLabel(m_screen);
    m_snapshot->setScaledContents(true);
    m_snapshot->hide();

    // Connecting / disconnected state.
    m_overlay = new QWidget(m_screen);
    auto *ol = new QVBoxLayout(m_overlay);
    ol->setContentsMargins(8, 8, 8, 8);
    ol->setSpacing(8);
    ol->addStretch(1);
    m_overlayIcon = new QLabel(m_overlay);
    m_overlayIcon->setAlignment(Qt::AlignCenter);
    m_overlayText = new QLabel(m_overlay);
    m_overlayText->setAlignment(Qt::AlignCenter);
    m_overlayText->setWordWrap(true);
    m_overlaySub = new QLabel(m_overlay);
    m_overlaySub->setAlignment(Qt::AlignCenter);
    m_overlaySub->setWordWrap(true);
    m_overlaySub->setStyleSheet("color: #A1A8B3; font-size: 11px;");
    m_reconnect = new QPushButton(tr("Yeniden bağlan"), m_overlay);
    m_reconnect->setCursor(Qt::PointingHandCursor);
    m_reconnect->setFocusPolicy(Qt::NoFocus);
    m_reconnect->setStyleSheet("QPushButton { background: #2A2416; border: 1px solid #5A4720; color: #F0C36A;"
                               " border-radius: 8px; padding: 5px 10px; font-size: 12px; }"
                               "QPushButton:hover { background: #352D1A; }");
    connect(m_reconnect, &QPushButton::clicked, this, [this]() { emit reconnectRequested(m_serial); });
    ol->addWidget(m_overlayIcon);
    ol->addWidget(m_overlayText);
    ol->addWidget(m_overlaySub);
    ol->addWidget(m_reconnect, 0, Qt::AlignHCenter);
    ol->addStretch(1);

    updateStyle();
    updateOverlay();
    setVideoWidth(m_videoWidth);
    InputSync::instance().addTile(this);
}

DeviceTile::~DeviceTile()
{
    InputSync::instance().removeTile(this);
    if (auto dev = qsc::IDeviceManage::getInstance().getDevice(m_serial)) {
        dev->deRegisterDeviceObserver(this);
    }
}

QPointer<qsc::IDevice> DeviceTile::device() const
{
    if (m_state == State::Disconnected) {
        return QPointer<qsc::IDevice>();
    }
    return qsc::IDeviceManage::getInstance().getDevice(m_serial);
}

// ---- identity ------------------------------------------------------------------

void DeviceTile::setDisplayName(const QString &name)
{
    m_name->setText(name);
    setToolTip(name == m_serial ? m_serial : name + " · " + m_serial);
}

QString DeviceTile::displayName() const
{
    return m_name->text();
}

void DeviceTile::setNumber(int number)
{
    m_number = number;
    m_num->setText(numberText());
}

QString DeviceTile::numberText() const
{
    return m_number > 0 ? QString("%1").arg(m_number, 2, 10, QChar('0')) : QString();
}

QString DeviceTile::connectionType() const
{
    // Wireless adb serials look like "192.168.1.20:5555".
    return m_serial.contains(':') ? QStringLiteral("Wi-Fi") : QStringLiteral("USB");
}

// ---- state & look ----------------------------------------------------------------

void DeviceTile::setState(State state)
{
    m_state = state;
    if (state != State::Connected) {
        m_gotFrame = false;
        m_video->hide();
    }
    updateStyle();
    updateOverlay();
}

bool DeviceTile::isSelected() const
{
    return m_twin ? m_twin->isSelected() : m_selected;
}

void DeviceTile::setSelected(bool selected)
{
    if (m_twin) {
        m_twin->setSelected(selected);
        return;
    }
    if (m_selected == selected) {
        return;
    }
    m_selected = selected;
    updateStyle();
    emit selectionChanged(m_serial, selected);
}

void DeviceTile::updateStyle()
{
    const bool sel = isSelected();
    QString border = px::kLine;
    QString bg = "#0B0D10";
    if (sel) {
        border = px::kAccentLine;
    } else if (m_state == State::Disconnected) {
        border = "#5A4720";
        bg = "#1C1A16";
    }
    m_ring->setStyleSheet(QString("#tileRing { background: %1; border-radius: 15px; }")
                              .arg(sel ? "rgba(91,141,239,0.32)" : "transparent"));
    m_screen->setStyleSheet(QString("#tileScreen { background: %1; border: 2px solid %2; border-radius: 12px; }").arg(bg, border));
    m_name->setStyleSheet(QString("font-weight: 600; font-size: 13px; color: %1;").arg(sel ? "#9DBBFF" : px::kText));
    const char *dot = m_state == State::Connected ? px::kOk : m_state == State::Disconnected ? px::kWarn : px::kAccentLine;
    m_dot->setStyleSheet(QString("background: %1; border-radius: 3px;").arg(dot));
}

void DeviceTile::updateOverlay()
{
    const bool live = m_state == State::Connected && m_gotFrame;
    const bool hasSnapshot = !m_snapshot->isHidden();
    m_overlay->setVisible(!live && !hasSnapshot);
    if (m_state == State::Disconnected) {
        m_overlayIcon->setPixmap(px::icon(px::fa::Unlink, 30, QColor(px::kWarn)).pixmap(30, 30));
        m_overlayText->setText(tr("Bağlantı koptu"));
        m_overlayText->setStyleSheet(QString("color: %1; font-size: 12px;").arg(px::kWarn));
        m_overlaySub->setText(tr("USB kablosunu ya da Wi-Fi'yi kontrol edin"));
        m_overlaySub->show();
        m_reconnect->show();
    } else {
        m_overlayIcon->setPixmap(px::icon(px::fa::Refresh, 22, QColor(px::kAccentLine)).pixmap(22, 22));
        m_overlayText->setText(tr("Bağlanıyor…"));
        m_overlayText->setStyleSheet(QString("color: %1; font-size: 12px;").arg(px::kMuted));
        m_overlaySub->hide();
        m_reconnect->hide();
    }
}

// ---- geometry ----------------------------------------------------------------------

float DeviceTile::ratio() const
{
    if (m_frameSize.isValid() && m_frameSize.height() > 0) {
        return 1.0f * m_frameSize.width() / m_frameSize.height();
    }
    return kDefaultRatio;
}

void DeviceTile::setVideoWidth(int videoWidth)
{
    m_videoWidth = qMax(60, videoWidth);
    applyVideoSize(QSize(m_videoWidth, qRound(m_videoWidth / ratio())));
}

void DeviceTile::fitInto(const QSize &area)
{
    const int pad = 2 * (kRing + kBorder);
    const int availW = qMax(80, area.width() - pad);
    const int availH = qMax(80, area.height() - pad);
    const float r = ratio();
    int w = availW;
    int h = qRound(w / r);
    if (h > availH) {
        h = availH;
        w = qRound(h * r);
    }
    applyVideoSize(QSize(w, h));
}

void DeviceTile::applyVideoSize(const QSize &vs)
{
    const int headerH = m_header->isHidden() ? 0 : kHeaderH + kHeaderGap;
    const int pad = 2 * (kRing + kBorder);
    setFixedSize(vs.width() + pad, headerH + vs.height() + pad);
    m_header->setGeometry(0, 0, width(), kHeaderH);
    m_ring->setGeometry(0, headerH, width(), vs.height() + pad);
    m_screen->setGeometry(kRing, kRing, vs.width() + 2 * kBorder, vs.height() + 2 * kBorder);
    const QRect inner(QPoint(kBorder, kBorder), vs);
    m_video->setGeometry(inner);
    m_snapshot->setGeometry(inner);
    m_overlay->setGeometry(inner);
}

void DeviceTile::setFrameSizeInternal(const QSize &size)
{
    if (!size.isValid() || size == m_frameSize) {
        return;
    }
    const bool ratioChanged = !m_frameSize.isValid() || (1.0f * size.width() / size.height()) != ratio();
    m_frameSize = size;
    m_video->setFrameSize(size);
    if (ratioChanged) {
        emit frameSizeChanged(m_serial);
    }
}

// ---- big view -------------------------------------------------------------------------

void DeviceTile::makeBigViewOf(DeviceTile *twin)
{
    if (!twin) {
        return;
    }
    m_twin = twin;
    m_header->hide();
    setDisplayName(twin->displayName());
    setNumber(twin->m_number);
    setFrameSizeInternal(twin->frameSize());
    m_state = twin->state();
    const QImage shot = twin->snapshot();
    if (!shot.isNull()) {
        m_snapshot->setPixmap(QPixmap::fromImage(shot));
        m_snapshot->show();
    }
    connect(twin, &DeviceTile::selectionChanged, this, [this]() { updateStyle(); });
    updateStyle();
    updateOverlay();
}

QImage DeviceTile::snapshot() const
{
    if (!m_gotFrame || m_video->isHidden()) {
        return QImage();
    }
    return m_video->grabFramebuffer();
}

// ---- qsc::DeviceObserver ----------------------------------------------------------------

void DeviceTile::onFrame(int width, int height, uint8_t *dataY, uint8_t *dataU, uint8_t *dataV,
                         int linesizeY, int linesizeU, int linesizeV)
{
    if (m_state == State::Disconnected) {
        return;
    }
    if (m_state != State::Connected) {
        m_state = State::Connected;
        updateStyle();
    }
    setFrameSizeInternal(QSize(width, height));
    ++s_framesReceived;
    if (!m_gotFrame) {
        m_gotFrame = true;
        m_video->show();
        m_snapshot->hide();
        updateOverlay();
        logRendererOnce();
    }
    // Do not upload textures for tiles that are not on screen.
    if (!isVisible()) {
        return;
    }
    m_video->updateTextures(dataY, dataU, dataV, linesizeY, linesizeU, linesizeV);
}

quint64 DeviceTile::s_framesReceived = 0;

void DeviceTile::logRendererOnce()
{
    // Diagnostics: which OpenGL implementation draws the tiles (a software
    // renderer makes many live tiles freeze the window).
    static bool done = false;
    if (done) {
        return;
    }
    QTimer::singleShot(500, this, [this]() {
        if (done || !m_video->context()) {
            return;
        }
        done = true;
        m_video->makeCurrent();
        QOpenGLFunctions *f = m_video->context()->functions();
        auto str = [f](GLenum e) {
            const GLubyte *s = f->glGetString(e);
            return s ? QString::fromLatin1(reinterpret_cast<const char *>(s)) : QString("?");
        };
        PxLog::write(QString("opengl: vendor=[%1] renderer=[%2] version=[%3] gles=%4")
                         .arg(str(GL_VENDOR), str(GL_RENDERER), str(GL_VERSION))
                         .arg(m_video->context()->isOpenGLES() ? "yes" : "no"));
        m_video->doneCurrent();
    });
}

void DeviceTile::onVideoSessionChanged(const QSize &size, bool clientResized)
{
    Q_UNUSED(clientResized);
    setFrameSizeInternal(size);
}

// ---- input --------------------------------------------------------------------------------

bool DeviceTile::handleSelectionMouse(QMouseEvent *event)
{
    const QEvent::Type t = event->type();
    const bool ctrl = event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier);
    if (event->button() == Qt::RightButton) {
        if (t == QEvent::MouseButtonPress) {
            if (isBigView()) {
                // Big view (as in Panda): right click = Back, or wake the screen if it is off.
                InputSync::instance().tileAction(this, "back");
            } else {
                emit contextMenuRequested(m_serial, event->globalPos());
            }
        }
        return true; // the right button itself never reaches the phone
    }
    if (event->button() == Qt::LeftButton && ctrl && (t == QEvent::MouseButtonPress || t == QEvent::MouseButtonDblClick)) {
        m_ctrlDrag = true;
        emit ctrlPressed(m_serial, event->globalPos());
        return true;
    }
    if (m_ctrlDrag && t == QEvent::MouseMove) {
        emit ctrlDragged(event->globalPos());
        return true;
    }
    if (m_ctrlDrag && t == QEvent::MouseButtonRelease && event->button() == Qt::LeftButton) {
        m_ctrlDrag = false;
        emit ctrlReleased(event->globalPos());
        return true;
    }
    return false;
}

bool DeviceTile::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_video) {
        return QFrame::eventFilter(watched, event);
    }
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove: {
        auto *me = static_cast<QMouseEvent *>(event);
        if (!handleSelectionMouse(me)) {
            handleMouse(me);
        }
        return true;
    }
    case QEvent::Wheel: {
        auto *we = static_cast<QWheelEvent *>(event);
        if (we->modifiers() & Qt::ControlModifier) {
            emit zoomRequested(we->angleDelta().y());
        } else {
            handleWheel(we);
        }
        return true;
    }
    default:
        break;
    }
    return QFrame::eventFilter(watched, event);
}

void DeviceTile::handleMouse(QMouseEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        setFocus(Qt::MouseFocusReason);
    }
    auto dev = device();
    if (!dev || !m_frameSize.isValid()) {
        return;
    }
    // Middle button = Home (as in VideoForm), mirrored to the selection.
    if (event->button() == Qt::MiddleButton) {
        if (event->type() == QEvent::MouseButtonPress && !dev->isCurrentCustomKeymap()) {
            InputSync::instance().tileAction(this, "home");
        }
        return;
    }
    // While dragging, Qt keeps delivering events to the GL widget even when the
    // pointer leaves it; clamp so the phone never gets out-of-range points.
    QPointF local = event->localPos();
    local.setX(qBound<qreal>(0, local.x(), m_video->width()));
    local.setY(qBound<qreal>(0, local.y(), m_video->height()));
    QMouseEvent mapped(event->type(), local, event->globalPos(), event->button(), event->buttons(), event->modifiers());
    InputSync::instance().mouseEvent(this, &mapped, m_video->size());
}

void DeviceTile::handleWheel(QWheelEvent *event)
{
    auto dev = device();
    if (!dev || !m_frameSize.isValid()) {
        return;
    }
    InputSync::instance().wheelEvent(this, event, m_video->size());
}

// Presses on the tile frame (name row, border) - never forwarded to the phone,
// and always accepted so they do not reach the grid (which would clear the selection).
void DeviceTile::mousePressEvent(QMouseEvent *event)
{
    handleSelectionMouse(event);
    setFocus(Qt::MouseFocusReason);
    event->accept();
}

void DeviceTile::mouseMoveEvent(QMouseEvent *event)
{
    handleSelectionMouse(event);
    event->accept();
}

void DeviceTile::mouseReleaseEvent(QMouseEvent *event)
{
    handleSelectionMouse(event);
    event->accept();
}

void DeviceTile::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (handleSelectionMouse(event)) {
        return;
    }
    // Double click on the name row opens the big view.
    if (event->button() == Qt::LeftButton && !isBigView() && m_header->geometry().contains(event->pos())) {
        emit bigViewRequested(m_serial);
    }
    event->accept();
}

void DeviceTile::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ControlModifier) {
        emit zoomRequested(event->angleDelta().y());
        event->accept();
        return;
    }
    event->ignore(); // let the grid scroll
}

void DeviceTile::keyPressEvent(QKeyEvent *event)
{
    if (isBigView() && (event->modifiers() & Qt::ControlModifier)) {
        switch (event->key()) {
        case Qt::Key_Left: emit navigateRequested(-1, 0); return;
        case Qt::Key_Right: emit navigateRequested(1, 0); return;
        case Qt::Key_Up: emit navigateRequested(0, -1); return;
        case Qt::Key_Down: emit navigateRequested(0, 1); return;
        default: break;
        }
    }
    auto dev = device();
    if (!dev || !m_frameSize.isValid()) {
        return;
    }
    InputSync::instance().keyEvent(this, event, m_video->size());
}

void DeviceTile::keyReleaseEvent(QKeyEvent *event)
{
    if (isBigView() && (event->modifiers() & Qt::ControlModifier)
        && (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right || event->key() == Qt::Key_Up
            || event->key() == Qt::Key_Down)) {
        return;
    }
    auto dev = device();
    if (!dev || !m_frameSize.isValid()) {
        return;
    }
    InputSync::instance().keyEvent(this, event, m_video->size());
}

bool DeviceTile::focusNextPrevChild(bool next)
{
    // Keep Tab / Shift+Tab for the phone instead of moving widget focus.
    Q_UNUSED(next);
    return false;
}

void DeviceTile::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void DeviceTile::dropEvent(QDropEvent *event)
{
    // GridWindow runs the install/push through the batch panel so the result
    // shows up in its table (and goes to all selected phones if this one is selected).
    QStringList files;
    const QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl &url : urls) {
        const QString file = url.toLocalFile();
        if (QFileInfo(file).isFile()) {
            files << file;
        }
    }
    if (!files.isEmpty()) {
        event->acceptProposedAction();
        emit filesDropped(m_serial, files);
    }
}
