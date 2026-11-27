// pandaX: single main window that shows every connected phone as a live tile.
// New file (not part of upstream QtScrcpy).
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDebug>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QLabel>
#include <QLineEdit>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>

#include "appmanagerpanel.h"
#include "config.h"
#include "devicetile.h"
#include "gridwindow.h"
#include "../groupcontroller/inputsync.h"

namespace {
GridWindow *g_gridWindow = nullptr;

constexpr int kSpacing = 8;
constexpr int kMinTileWidth = 120;
constexpr int kMaxTileWidth = 480;
constexpr int kDefaultTileWidth = 180;
constexpr int kConnectTimeoutMs = 20000;

// Grid defaults from plan 3.4: small, low-bitrate streams so many phones fit.
constexpr quint16 kGridMaxSize = 640;
constexpr quint32 kGridBitRate = 2000000;
constexpr quint32 kGridMaxFps = 20;

QString resolveServerPath()
{
    QString path = QString::fromLocal8Bit(qgetenv("QTSCRCPY_SERVER_PATH"));
    if (path.isEmpty() || !QFileInfo(path).isFile()) {
        path = QCoreApplication::applicationDirPath() + "/scrcpy-server";
    }
    return path;
}
} // namespace

GridWindow::GridWindow(QWidget *settingsWindow, QWidget *parent)
    : QMainWindow(parent), m_settingsWindow(settingsWindow)
{
    g_gridWindow = this;
    setWindowTitle("pandaX");
    resize(1280, 800);
    buildUi();

    auto &dm = qsc::IDeviceManage::getInstance();
    connect(&dm, &qsc::IDeviceManage::deviceConnected, this, &GridWindow::onDeviceConnected);
    connect(&dm, &qsc::IDeviceManage::deviceDisconnected, this, &GridWindow::onDeviceDisconnected);
    connect(&m_adb, &qsc::AdbProcess::adbProcessResult, this, &GridWindow::onAdbResult);

    m_pendingTimeout.setSingleShot(true);
    connect(&m_pendingTimeout, &QTimer::timeout, this, [this]() {
        qWarning() << "connection timed out:" << m_pendingSerial;
        finishPending(m_pendingSerial);
    });

    // Developer aid: PANDAX_DEMO_TILES=N adds N placeholder tiles so the grid
    // layout can be checked without phones attached.
    const int demoTiles = qEnvironmentVariableIntValue("PANDAX_DEMO_TILES");
    for (int i = 0; i < demoTiles; ++i) {
        DeviceTile *tile = ensureTile(QString("demo-%1").arg(i + 1, 2, 10, QChar('0')));
        tile->setConnected(false);
    }

    // Connect the phones that are already plugged in.
    QTimer::singleShot(500, this, &GridWindow::connectAllPhones);
}

GridWindow::~GridWindow()
{
    // Tiles deregister themselves from their devices in their destructors.
    g_gridWindow = nullptr;
}

bool GridWindow::isActive()
{
    return g_gridWindow != nullptr;
}

void GridWindow::bringToFront()
{
    show();
    setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    raise();
    activateWindow();
}

void GridWindow::buildUi()
{
    auto *tb = addToolBar(tr("Araçlar"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextOnly);

    tb->addAction(tr("Telefonları bağla"), this, &GridWindow::connectAllPhones)
        ->setToolTip(tr("USB / kablosuz bağlı tüm telefonları bulup ızgaraya ekler"));
    tb->addSeparator();
    tb->addAction(tr("Tümünü seç"), this, [this]() {
        for (auto *t : qAsConst(m_tiles)) {
            t->setSelected(true);
        }
    });
    tb->addAction(tr("Hiçbirini seçme"), this, [this]() {
        for (auto *t : qAsConst(m_tiles)) {
            t->setSelected(false);
        }
    });
    tb->addSeparator();

    // Sync toggle: when on, input on any tile is mirrored to the selected phones.
    m_syncAction = tb->addAction(QString());
    m_syncAction->setCheckable(true);
    m_syncAction->setToolTip(tr("Açıkken bir telefona yapılan tıklama, kaydırma ve tuşlar seçili tüm "
                                "telefonlarda aynı (oransal) noktaya uygulanır."));
    connect(m_syncAction, &QAction::toggled, &InputSync::instance(), &InputSync::setEnabled);
    connect(&InputSync::instance(), &InputSync::enabledChanged, this, [this](bool on) {
        m_syncAction->setChecked(on);
        updateSyncButton();
        updateStatus();
    });
    if (QWidget *w = tb->widgetForAction(m_syncAction)) {
        w->setObjectName("syncButton");
        w->setMinimumWidth(130);
    }
    updateSyncButton();
    tb->addSeparator();

    tb->addWidget(new QLabel(tr(" Karo boyutu "), tb));
    m_sizeSlider = new QSlider(Qt::Horizontal, tb);
    m_sizeSlider->setRange(kMinTileWidth, kMaxTileWidth);
    m_sizeSlider->setValue(kDefaultTileWidth);
    m_sizeSlider->setFixedWidth(160);
    m_sizeSlider->setFocusPolicy(Qt::NoFocus);
    connect(m_sizeSlider, &QSlider::valueChanged, this, [this]() { relayout(); });
    tb->addWidget(m_sizeSlider);
    tb->addSeparator();

    m_appsAction = tb->addAction(tr("Uygulama yönetimi"));
    m_appsAction->setCheckable(true);
    m_appsAction->setToolTip(tr("Seçili telefonlara toplu APK kurma, kaldırma, açma, durdurma, veri temizleme ve dosya gönderme"));
    tb->addSeparator();

    m_backAction = tb->addAction(tr("◀ Izgaraya dön"), this, &GridWindow::leaveFocus);
    m_backAction->setVisible(false);

    auto *spacer = new QWidget(tb);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(spacer);
    tb->addAction(tr("Bağlantı ve ayarlar"), this, [this]() {
        if (m_settingsWindow) {
            m_settingsWindow->show();
            m_settingsWindow->raise();
            m_settingsWindow->activateWindow();
        }
    });

    // Second row: phone keys and text input for the selected phones.
    addToolBarBreak();
    auto *keys = addToolBar(tr("Tuşlar"));
    keys->setMovable(false);
    keys->setToolButtonStyle(Qt::ToolButtonTextOnly);
    keys->addWidget(new QLabel(tr(" Seçili telefonlara: "), keys));
    auto addKey = [this, keys](const QString &text, const QString &tip, std::function<void(qsc::IDevice *)> fn) {
        QAction *a = keys->addAction(text, this, [this, fn]() { reportSent(InputSync::instance().toTargets(fn)); });
        a->setToolTip(tip);
    };
    addKey(tr("◁ Geri"), tr("Geri tuşu"), [](qsc::IDevice *d) { d->postGoBack(); });
    addKey(tr("○ Ana ekran"), tr("Ana ekran tuşu"), [](qsc::IDevice *d) { d->postGoHome(); });
    addKey(tr("□ Son uygulamalar"), tr("Son uygulamalar tuşu"), [](qsc::IDevice *d) { d->postAppSwitch(); });
    addKey(tr("⏻ Güç"), tr("Güç tuşu (ekranı açar/kapatır)"), [](qsc::IDevice *d) { d->postPower(); });
    addKey(tr("Ses +"), tr("Sesi aç"), [](qsc::IDevice *d) { d->postVolumeUp(); });
    addKey(tr("Ses −"), tr("Sesi kıs"), [](qsc::IDevice *d) { d->postVolumeDown(); });
    keys->addSeparator();

    m_textEdit = new QLineEdit(keys);
    m_textEdit->setPlaceholderText(tr("Gönderilecek metin (Türkçe karakter ve emoji desteklenir)"));
    m_textEdit->setMinimumWidth(260);
    m_textEdit->setClearButtonEnabled(true);
    keys->addWidget(m_textEdit);
    auto sendText = [this]() {
        const QString text = m_textEdit->text();
        if (text.isEmpty()) {
            return;
        }
        const int n = InputSync::instance().sendText(text);
        reportSent(n);
        if (n > 0) {
            m_textEdit->clear();
        }
    };
    connect(m_textEdit, &QLineEdit::returnPressed, this, sendText);
    keys->addAction(tr("Gönder"), this, sendText)
        ->setToolTip(tr("Metni telefondaki odaklı yazı alanına yazar (Enter ile de gönderilir)"));

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(false);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->setStyleSheet("background: #101010;");
    m_container = new QWidget();
    m_container->setObjectName("gridContainer");
    m_container->setStyleSheet("#gridContainer { background: #101010; }");
    m_scroll->setWidget(m_container);
    // Lay out whenever the visible area changes size (window resize, toolbar
    // wrap, first show); the main window's own resize event fires too early.
    m_scroll->viewport()->installEventFilter(this);
    setCentralWidget(m_scroll);

    m_emptyHint = new QLabel(m_container);
    m_emptyHint->setAlignment(Qt::AlignCenter);
    m_emptyHint->setWordWrap(true);
    m_emptyHint->setStyleSheet("color: #8a8a8a; font-size: 15px; border: none; background: transparent;");
    m_emptyHint->setText(tr("Bağlı telefon yok.\n\nTelefonu USB ile bağlayın, USB hata ayıklamayı açın ve "
                            "telefonda çıkan izni onaylayın. Sonra \"Telefonları bağla\" düğmesine basın."));

    // Batch app management as a side panel (plan 3.3).
    m_appPanel = new AppManagerPanel([this]() {
        QList<AppManagerPanel::Phone> phones;
        for (const QString &serial : qAsConst(m_order)) {
            DeviceTile *t = m_tiles.value(serial);
            if (t && t->isSelected()) {
                phones.append({serial, t->displayName()});
            }
        }
        return phones;
    });
    connect(m_appPanel, &AppManagerPanel::message, this, [this](const QString &m) { statusBar()->showMessage(m, 5000); });
    m_appDock = new QDockWidget(tr("Uygulama yönetimi"), this);
    m_appDock->setObjectName("appDock");
    m_appDock->setWidget(m_appPanel);
    m_appDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
    m_appDock->setMinimumWidth(380);
    addDockWidget(Qt::RightDockWidgetArea, m_appDock);
    m_appDock->hide();
    connect(m_appsAction, &QAction::toggled, m_appDock, &QDockWidget::setVisible);
    connect(m_appDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        // visibilityChanged also fires when the window is minimized; only sync on real hide/show.
        if (!isMinimized()) {
            m_appsAction->setChecked(visible);
        }
    });
    setAcceptDrops(true);

    m_statusLabel = new QLabel(this);
    statusBar()->addWidget(m_statusLabel, 1);
    updateStatus();
    relayout();
}

// ---- connecting -------------------------------------------------------------

void GridWindow::connectAllPhones()
{
    if (m_adb.isRuning()) {
        return;
    }
    m_statusLabel->setText(tr("Telefonlar aranıyor…"));
    m_adb.execute("", QStringList() << "devices");
}

void GridWindow::onAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT result)
{
    if (result == qsc::AdbProcess::AER_ERROR_START || result == qsc::AdbProcess::AER_ERROR_MISSING_BINARY
        || result == qsc::AdbProcess::AER_ERROR_EXEC) {
        m_statusLabel->setText(tr("adb çalıştırılamadı: %1").arg(m_adb.getErrorOut().trimmed()));
        return;
    }
    if (result != qsc::AdbProcess::AER_SUCCESS_EXEC) {
        return;
    }

    const QStringList serials = m_adb.getDevicesSerialFromStdOut();
    const int unauthorized = m_adb.getStdOut().count("\tunauthorized");
    int added = 0;
    for (const QString &serial : serials) {
        const bool connected = qsc::IDeviceManage::getInstance().getDevice(serial);
        if (connected || serial == m_pendingSerial || m_connectQueue.contains(serial)) {
            continue;
        }
        m_connectQueue.append(serial);
        ensureTile(serial)->setConnected(true);
        ++added;
    }
    updateStatus();
    if (unauthorized > 0) {
        statusBar()->showMessage(tr("%1 telefon izin bekliyor: telefonda \"USB hata ayıklamaya izin ver\" "
                                    "sorusunu onaylayın.").arg(unauthorized), 10000);
    } else if (serials.isEmpty()) {
        statusBar()->showMessage(tr("adb hiçbir telefon bulamadı."), 5000);
    } else if (added == 0) {
        statusBar()->showMessage(tr("Tüm telefonlar zaten bağlı."), 3000);
    }
    connectNextInQueue();
}

qsc::DeviceParams GridWindow::gridParams(const QString &serial)
{
    Config &cfg = Config::getInstance();
    qsc::DeviceParams params;
    params.serial = serial;
    params.serverLocalPath = resolveServerPath();
    params.serverRemotePath = cfg.getServerPath();
    params.pushFilePath = cfg.getPushFilePath();
    params.logLevel = cfg.getLogLevel();
    params.codecOptions = cfg.getCodecOptions();
    params.codecName = cfg.getCodecName();
    params.renderExpiredFrames = cfg.getRenderExpiredFrames();
    params.maxSize = kGridMaxSize;
    params.bitRate = kGridBitRate;
    params.maxFps = kGridMaxFps;
    params.display = true;
    params.useReverse = true;
    params.scid = QRandomGenerator::global()->bounded(1, 10000) & 0x7FFFFFFF;
    // A distinct local port per attempt so a stuck attempt never blocks the next.
    params.localPort = m_nextPort;
    m_nextPort = (m_nextPort >= 27183 + 999) ? 27183 : m_nextPort + 1;
    return params;
}

void GridWindow::connectNextInQueue()
{
    while (m_pendingSerial.isEmpty() && !m_connectQueue.isEmpty()) {
        const QString serial = m_connectQueue.takeFirst();
        if (qsc::IDeviceManage::getInstance().getDevice(serial)) {
            continue;
        }
        if (qsc::IDeviceManage::getInstance().connectDevice(gridParams(serial))) {
            m_pendingSerial = serial;
            m_pendingTimeout.start(kConnectTimeoutMs);
        } else if (auto *tile = m_tiles.value(serial)) {
            tile->setConnected(false);
        }
    }
    updateStatus();
}

void GridWindow::finishPending(const QString &serial)
{
    if (serial.isEmpty() || serial != m_pendingSerial) {
        return;
    }
    m_pendingTimeout.stop();
    m_pendingSerial.clear();
    connectNextInQueue();
}

void GridWindow::onDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size)
{
    Q_UNUSED(size);
    if (success) {
        DeviceTile *tile = ensureTile(serial);
        tile->setConnected(true);
        QString name = Config::getInstance().getNickName(serial);
        if (name.isEmpty()) {
            name = deviceName.isEmpty() ? serial : deviceName;
        }
        tile->setDisplayName(name);
        if (auto device = qsc::IDeviceManage::getInstance().getDevice(serial)) {
            device->registerDeviceObserver(tile);
        }
    } else if (auto *tile = m_tiles.value(serial)) {
        tile->setConnected(false);
    }
    finishPending(serial);
    updateStatus();
}

void GridWindow::onDeviceDisconnected(const QString &serial)
{
    if (auto *tile = m_tiles.value(serial)) {
        if (auto device = qsc::IDeviceManage::getInstance().getDevice(serial)) {
            device->deRegisterDeviceObserver(tile);
        }
        tile->setConnected(false);
    }
    finishPending(serial);
    updateStatus();
}

// ---- tiles & layout ---------------------------------------------------------

DeviceTile *GridWindow::ensureTile(const QString &serial)
{
    if (auto *tile = m_tiles.value(serial)) {
        return tile;
    }
    auto *tile = new DeviceTile(serial, m_container);
    connect(tile, &DeviceTile::frameSizeChanged, this, [this]() { relayout(); });
    connect(tile, &DeviceTile::focusRequested, this, [this](const QString &s) {
        if (m_focusSerial == s) {
            leaveFocus();
        } else {
            enterFocus(s);
        }
    });
    connect(tile, &DeviceTile::closeRequested, this, [this](const QString &s) { removeTile(s); });
    connect(tile, &DeviceTile::selectionChanged, this, [this]() { updateStatus(); });
    connect(tile, &DeviceTile::filesDropped, this, [this](const QString &s, const QStringList &files) {
        // Dropped on a selected tile -> all selected phones; otherwise just this one.
        QList<AppManagerPanel::Phone> phones;
        DeviceTile *src = m_tiles.value(s);
        if (src && src->isSelected()) {
            for (const QString &serial : qAsConst(m_order)) {
                DeviceTile *t = m_tiles.value(serial);
                if (t && t->isSelected()) {
                    phones.append({serial, t->displayName()});
                }
            }
        } else if (src) {
            phones.append({s, src->displayName()});
        }
        runFiles(phones, files);
    });
    m_tiles.insert(serial, tile);
    m_order.append(serial);
    tile->show();
    relayout();
    return tile;
}

void GridWindow::removeTile(const QString &serial)
{
    DeviceTile *tile = m_tiles.value(serial);
    if (!tile) {
        return;
    }
    if (m_focusSerial == serial) {
        leaveFocus();
    }
    m_connectQueue.removeAll(serial);
    if (auto device = qsc::IDeviceManage::getInstance().getDevice(serial)) {
        device->deRegisterDeviceObserver(tile);
        qsc::IDeviceManage::getInstance().disconnectDevice(serial);
    }
    m_tiles.remove(serial);
    m_order.removeAll(serial);
    tile->deleteLater();
    relayout();
    updateStatus();
}

void GridWindow::relayout()
{
    if (!m_scroll || !m_container) {
        return;
    }
    // Reserve the scroll bar's width up front so tiles never jump when it appears.
    const int viewW = m_scroll->width() - m_scroll->verticalScrollBar()->sizeHint().width();
    const int viewH = m_scroll->viewport()->height();

    if (!m_focusSerial.isEmpty()) {
        DeviceTile *tile = m_tiles.value(m_focusSerial);
        if (tile) {
            tile->fitInto(QSize(viewW - 2 * kSpacing, viewH - 2 * kSpacing));
            tile->move(qMax(kSpacing, (viewW - tile->width()) / 2), kSpacing);
        }
        m_container->resize(viewW, viewH);
        return;
    }

    m_emptyHint->setVisible(m_order.isEmpty());
    if (m_order.isEmpty()) {
        m_container->resize(viewW, viewH);
        m_emptyHint->setGeometry(40, 0, qMax(100, viewW - 80), viewH);
        return;
    }

    // Flow layout: as many tiles per row as the window width allows.
    const int tileVideoW = m_sizeSlider->value();
    int x = kSpacing;
    int y = kSpacing;
    int rowH = 0;
    for (const QString &serial : qAsConst(m_order)) {
        DeviceTile *tile = m_tiles.value(serial);
        if (!tile) {
            continue;
        }
        tile->setVideoWidth(tileVideoW);
        if (x > kSpacing && x + tile->width() + kSpacing > viewW) {
            x = kSpacing;
            y += rowH + kSpacing;
            rowH = 0;
        }
        tile->move(x, y);
        tile->show();
        x += tile->width() + kSpacing;
        rowH = qMax(rowH, tile->height());
    }
    m_container->resize(viewW, y + rowH + kSpacing);
}

void GridWindow::enterFocus(const QString &serial)
{
    if (!m_tiles.contains(serial)) {
        return;
    }
    m_focusSerial = serial;
    for (auto it = m_tiles.cbegin(); it != m_tiles.cend(); ++it) {
        it.value()->setVisible(it.key() == serial);
    }
    m_emptyHint->hide();
    m_backAction->setVisible(true);
    m_scroll->verticalScrollBar()->setValue(0);
    relayout();
    m_tiles.value(serial)->setFocus();
}

void GridWindow::leaveFocus()
{
    if (m_focusSerial.isEmpty()) {
        return;
    }
    m_focusSerial.clear();
    m_backAction->setVisible(false);
    for (auto *t : qAsConst(m_tiles)) {
        t->show();
    }
    relayout();
}

void GridWindow::updateSyncButton()
{
    const bool on = InputSync::instance().isEnabled();
    m_syncAction->setText(on ? tr("Senkron: AÇIK") : tr("Senkron: KAPALI"));
    QWidget *w = findChild<QWidget *>("syncButton");
    if (w) {
        w->setStyleSheet(on ? "QToolButton#syncButton { background: #0b6e2a; color: white; font-weight: bold; }"
                            : "QToolButton#syncButton { color: #c8c8c8; }");
    }
}

void GridWindow::reportSent(int count)
{
    if (count == 0) {
        statusBar()->showMessage(tr("Gönderilecek telefon yok: önce telefon seçin ya da bir telefona tıklayın."), 4000);
    } else {
        statusBar()->showMessage(tr("%1 telefona gönderildi.").arg(count), 2000);
    }
}

void GridWindow::updateStatus()
{
    int connected = 0;
    int selected = 0;
    for (auto *t : qAsConst(m_tiles)) {
        connected += t->isConnected() && qsc::IDeviceManage::getInstance().getDevice(t->serial()) ? 1 : 0;
        selected += t->isSelected() ? 1 : 0;
    }
    QString text = tr("%1 telefon · %2 bağlı · %3 seçili").arg(m_tiles.size()).arg(connected).arg(selected);
    if (InputSync::instance().isEnabled()) {
        text += tr(" · senkron açık");
    }
    const int waiting = m_connectQueue.size() + (m_pendingSerial.isEmpty() ? 0 : 1);
    if (waiting > 0) {
        text += tr(" · %1 bağlanıyor").arg(waiting);
    }
    m_statusLabel->setText(text);
}

void GridWindow::runFiles(const QList<QPair<QString, QString>> &phones, const QStringList &files)
{
    if (phones.isEmpty()) {
        statusBar()->showMessage(tr("Önce ızgarada en az bir telefon seçin."), 5000);
        return;
    }
    m_appDock->show();
    m_appPanel->installOrPush(phones, files);
    statusBar()->showMessage(tr("%1 dosya, %2 telefon için sıraya alındı.").arg(files.size()).arg(phones.size()), 4000);
}

void GridWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void GridWindow::dropEvent(QDropEvent *event)
{
    // Dropped on the window (not on a tile): goes to the selected phones.
    QStringList files;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (QFileInfo(url.toLocalFile()).isFile()) {
            files << url.toLocalFile();
        }
    }
    if (files.isEmpty()) {
        return;
    }
    event->acceptProposedAction();
    QList<AppManagerPanel::Phone> phones;
    for (const QString &serial : qAsConst(m_order)) {
        DeviceTile *t = m_tiles.value(serial);
        if (t && t->isSelected()) {
            phones.append({serial, t->displayName()});
        }
    }
    runFiles(phones, files);
}

bool GridWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (m_scroll && watched == m_scroll->viewport() && event->type() == QEvent::Resize) {
        relayout();
    }
    return QMainWindow::eventFilter(watched, event);
}

void GridWindow::closeEvent(QCloseEvent *event)
{
    // The grid is the main window: closing it quits the application.
    event->accept();
    qApp->quit();
}
