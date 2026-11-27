// pandaX: grid tile showing one phone's live screen inside GridWindow.
// New file (not part of upstream QtScrcpy). Event forwarding follows
// VideoForm (ui/videoform.cpp) so behavior matches the original window.
#include <QCheckBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include "config.h"
#include "devicetile.h"
#include "qyuvopenglwidget.h"
#include "../groupcontroller/inputsync.h"

namespace {
constexpr int kStripHeight = 26;
constexpr int kBorder = 2;
// Typical phone portrait ratio until the first frame tells us the real one.
constexpr float kDefaultRatio = 9.0f / 19.5f;
}

DeviceTile::DeviceTile(const QString &serial, QWidget *parent)
    : QFrame(parent), m_serial(serial)
{
    setObjectName("deviceTile");
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(kBorder, kBorder, kBorder, kBorder);
    root->setSpacing(0);

    // Video area. The GL widget is positioned manually so it keeps the
    // phone's aspect ratio inside the holder.
    m_videoHolder = new QWidget(this);
    m_videoHolder->setObjectName("tileVideoHolder");
    m_video = new QYUVOpenGLWidget(m_videoHolder);
    m_video->setMouseTracking(false);
    m_video->installEventFilter(this);
    m_video->hide();

    m_overlay = new QLabel(tr("Bağlanıyor…"), m_videoHolder);
    m_overlay->setAlignment(Qt::AlignCenter);
    m_overlay->setWordWrap(true);
    m_overlay->setObjectName("tileOverlay");
    root->addWidget(m_videoHolder, 1);

    // Bottom strip: select box, name, status/FPS, close.
    auto *strip = new QWidget(this);
    strip->setObjectName("tileStrip");
    strip->setFixedHeight(kStripHeight);
    auto *sl = new QHBoxLayout(strip);
    sl->setContentsMargins(4, 0, 2, 0);
    sl->setSpacing(4);

    m_select = new QCheckBox(strip);
    m_select->setToolTip(tr("Senkron kontrol için seç"));
    m_select->setFocusPolicy(Qt::NoFocus);
    connect(m_select, &QCheckBox::toggled, this, [this](bool on) {
        updateStyle();
        emit selectionChanged(m_serial, on);
    });

    m_name = new QLabel(serial, strip);
    m_name->setMinimumWidth(10);
    m_name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_name->setToolTip(serial);

    m_status = new QLabel(strip);
    m_status->setObjectName("tileStatus");

    m_closeBtn = new QToolButton(strip);
    m_closeBtn->setText(QStringLiteral("✕"));
    m_closeBtn->setAutoRaise(true);
    m_closeBtn->setFocusPolicy(Qt::NoFocus);
    m_closeBtn->setToolTip(tr("Bağlantıyı kes ve kaldır"));
    connect(m_closeBtn, &QToolButton::clicked, this, [this]() { emit closeRequested(m_serial); });

    sl->addWidget(m_select);
    sl->addWidget(m_name, 1);
    sl->addWidget(m_status);
    sl->addWidget(m_closeBtn);
    root->addWidget(strip);

    strip->setToolTip(tr("Büyük görünüm için çift tıklayın"));
    updateStyle();
    setVideoWidth(m_videoWidth);
    InputSync::instance().addTile(this);
}

DeviceTile::~DeviceTile()
{
    InputSync::instance().removeTile(this);
    auto dev = device();
    if (dev) {
        dev->deRegisterDeviceObserver(this);
    }
}

QPointer<qsc::IDevice> DeviceTile::device() const
{
    if (!m_connected) {
        return QPointer<qsc::IDevice>();
    }
    return qsc::IDeviceManage::getInstance().getDevice(m_serial);
}

void DeviceTile::setDisplayName(const QString &name)
{
    m_name->setText(name);
    m_name->setToolTip(name == m_serial ? m_serial : name + " (" + m_serial + ")");
}

QString DeviceTile::displayName() const
{
    return m_name->text();
}

void DeviceTile::setConnected(bool connected)
{
    m_connected = connected;
    if (connected) {
        m_overlay->setText(tr("Bağlanıyor…"));
        m_overlay->show();
        m_status->clear();
    } else {
        m_video->hide();
        m_overlay->setText(tr("Bağlantı koptu"));
        m_overlay->show();
        m_status->setText(tr("koptu"));
    }
    updateStyle();
}

bool DeviceTile::isSelected() const
{
    return m_select->isChecked();
}

void DeviceTile::setSelected(bool selected)
{
    m_select->setChecked(selected);
}

float DeviceTile::ratio() const
{
    if (m_frameSize.isValid() && m_frameSize.height() > 0) {
        return 1.0f * m_frameSize.width() / m_frameSize.height();
    }
    return kDefaultRatio;
}

void DeviceTile::setVideoWidth(int videoWidth)
{
    m_videoWidth = qMax(80, videoWidth);
    const int h = qRound(m_videoWidth / ratio());
    applyVideoSize(QSize(m_videoWidth, h));
}

void DeviceTile::fitInto(const QSize &area)
{
    const int availW = qMax(80, area.width() - 2 * kBorder);
    const int availH = qMax(80, area.height() - 2 * kBorder - kStripHeight);
    const float r = ratio();
    int w = availW;
    int h = qRound(w / r);
    if (h > availH) {
        h = availH;
        w = qRound(h * r);
    }
    applyVideoSize(QSize(w, h));
}

void DeviceTile::applyVideoSize(const QSize &videoSize)
{
    setFixedSize(videoSize.width() + 2 * kBorder, videoSize.height() + 2 * kBorder + kStripHeight);
    m_videoHolder->setFixedSize(videoSize);
    m_video->setGeometry(QRect(QPoint(0, 0), videoSize));
    m_overlay->setGeometry(QRect(QPoint(0, 0), videoSize));
}

void DeviceTile::updateStyle()
{
    QString border = "#3a3a3a";
    if (!m_connected) {
        border = "#7a3a3a";
    } else if (isSelected()) {
        border = "#0078d4";
    }
    setStyleSheet(QString(R"(
        #deviceTile { background: #151515; border: %1px solid %2; border-radius: 3px; }
        #tileVideoHolder { background: #000000; }
        #tileOverlay { color: #9a9a9a; background: %3; }
        #tileStrip { background: #202020; }
        #tileStrip QLabel { border: none; background: transparent; padding: 0px; color: #d0d0d0; }
        #tileStrip QToolButton { border: none; background: transparent; color: #9a9a9a; padding: 0px 4px; }
        #tileStrip QToolButton:hover { color: #ff6b6b; }
        #tileStrip QLabel#tileStatus { color: %4; }
    )").arg(kBorder).arg(border).arg(m_connected ? "#000000" : "#2a2a2a").arg(m_connected ? "#6fcf6f" : "#e07070"));
}

void DeviceTile::setFrameSizeInternal(const QSize &size)
{
    if (!size.isValid() || size == m_frameSize) {
        return;
    }
    const bool ratioChanged = !m_frameSize.isValid()
        || (1.0f * size.width() / size.height()) != ratio();
    m_frameSize = size;
    m_video->setFrameSize(size);
    if (ratioChanged) {
        emit frameSizeChanged(m_serial);
    }
}

// ---- qsc::DeviceObserver ----------------------------------------------------

void DeviceTile::onFrame(int width, int height, uint8_t *dataY, uint8_t *dataU, uint8_t *dataV,
                         int linesizeY, int linesizeU, int linesizeV)
{
    if (!m_connected) {
        return;
    }
    if (m_video->isHidden()) {
        m_overlay->hide();
        m_video->show();
    }
    setFrameSizeInternal(QSize(width, height));
    // Do not upload textures for tiles that are not on screen (e.g. hidden
    // while another phone is in focus view).
    if (!isVisible()) {
        return;
    }
    m_video->updateTextures(dataY, dataU, dataV, linesizeY, linesizeU, linesizeV);
}

void DeviceTile::updateFPS(quint32 fps)
{
    m_status->setText(QString("%1 fps").arg(fps));
}

void DeviceTile::onVideoSessionChanged(const QSize &size, bool clientResized)
{
    Q_UNUSED(clientResized);
    setFrameSizeInternal(size);
}

// ---- input -----------------------------------------------------------------

bool DeviceTile::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_video) {
        return QFrame::eventFilter(watched, event);
    }
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
        handleMouse(static_cast<QMouseEvent *>(event));
        return true;
    case QEvent::Wheel:
        handleWheel(static_cast<QWheelEvent *>(event));
        return true;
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

    // Same shortcuts as VideoForm: right = Back, middle = Home (mirrored to the
    // selected phones when sync is on).
    if (event->type() == QEvent::MouseButtonPress && !dev->isCurrentCustomKeymap()) {
        if (event->button() == Qt::RightButton) {
            InputSync::instance().tileAction(this, [](qsc::IDevice *d) { d->postGoBack(); });
            return;
        }
        if (event->button() == Qt::MiddleButton) {
            InputSync::instance().tileAction(this, [](qsc::IDevice *d) { d->postGoHome(); });
            return;
        }
    }
    if (event->button() == Qt::RightButton || event->button() == Qt::MiddleButton) {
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

void DeviceTile::keyPressEvent(QKeyEvent *event)
{
    auto dev = device();
    if (!dev || !m_frameSize.isValid()) {
        return;
    }
    InputSync::instance().keyEvent(this, event, m_video->size());
}

void DeviceTile::keyReleaseEvent(QKeyEvent *event)
{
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

void DeviceTile::mouseDoubleClickEvent(QMouseEvent *event)
{
    // Only reached for clicks outside the video (the strip / border).
    if (event->button() == Qt::LeftButton) {
        emit focusRequested(m_serial);
    }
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
