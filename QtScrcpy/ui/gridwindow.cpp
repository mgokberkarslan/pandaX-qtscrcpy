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
#include "automationpanel.h"
#include "config.h"
#include "devicetile.h"
#include "pandasettings.h"
#include "settingsdialog.h"
#include "gridwindow.h"
#include "../groupcontroller/inputsync.h"

namespace {
GridWindow *g_gridWindow = nullptr;

constexpr int kSpacing = 8;
constexpr int kMinTileWidth = 120;
constexpr int kMaxTileWidth = 480;
constexpr int kDefaultTileWidth = 180;
constexpr int kConnectTimeoutMs = 20000;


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

    // Connect the phones that are already plugged in, then keep watching adb
    // for newly plugged / dropped phones (plan 3.5).
    QTimer::singleShot(500, this, &GridWindow::connectAllPhones);
    m_pollTimer.setInterval(3000);
    connect(&m_pollTimer, &QTimer::timeout, this, &GridWindow::pollDevices);
    m_pollTimer.start();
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
    m_autoAction = tb->addAction(tr("Otomasyon"));
    m_autoAction->setCheckable(true);
    m_autoAction->setToolTip(tr("Telefon grupları, makro kaydet/oynat ve zamanlanmış görevler"));
    tb->addSeparator();

    m_backAction = tb->addAction(tr("◀ Izgaraya dön"), this, &GridWindow::leaveFocus);
    m_backAction->setVisible(false);

    auto *spacer = new QWidget(tb);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(spacer);
    tb->addAction(tr("Kablosuza geçir"), this, &GridWindow::switchSelectedToWireless)
        ->setToolTip(tr("Seçili USB telefonları Wi-Fi bağlantısına geçirir (telefon ve bilgisayar aynı ağda olmalı)"));
    tb->addAction(tr("Ayarlar"), this, [this]() {
        SettingsDialog dlg(m_settingsWindow, this);
        connect(&dlg, &SettingsDialog::settingsSaved, this, [this]() {
            m_appPanel->applySettings();
            statusBar()->showMessage(tr("Ayarlar kaydedildi."), 3000);
        });
        dlg.exec();
    });

    // Second row: phone keys and text input for the selected phones.
    addToolBarBreak();
    auto *keys = addToolBar(tr("Tuşlar"));
    keys->setMovable(false);
    keys->setToolButtonStyle(Qt::ToolButtonTextOnly);
    keys->addWidget(new QLabel(tr(" Seçili telefonlara: "), keys));
    auto addKey = [this, keys](const QString &text, const QString &tip, const QString &action) {
        QAction *a = keys->addAction(text, this, [this, action]() { reportSent(InputSync::instance().actionToTargets(action)); });
        a->setToolTip(tip);
    };
    addKey(tr("◁ Geri"), tr("Geri tuşu"), "back");
    addKey(tr("○ Ana ekran"), tr("Ana ekran tuşu"), "home");
    addKey(tr("□ Son uygulamalar"), tr("Son uygulamalar tuşu"), "appSwitch");
    addKey(tr("⏻ Güç"), tr("Güç tuşu (ekranı açar/kapatır)"), "power");
    addKey(tr("Ses +"), tr("Sesi aç"), "volumeUp");
    addKey(tr("Ses −"), tr("Sesi kıs"), "volumeDown");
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

    // Stage 7: groups, macros, scheduled tasks (plan 3.7).
    AutomationPanel::Host host;
    host.selectedSerials = [this]() {
        QStringList out;
        for (const QString &serial : qAsConst(m_order)) {
            DeviceTile *t = m_tiles.value(serial);
            if (t && t->isSelected()) {
                out << serial;
            }
        }
        return out;
    };
    host.allSerials = [this]() { return m_order; };
    host.selectSerials = [this](const QStringList &serials) {
        for (auto *t : qAsConst(m_tiles)) {
            t->setSelected(serials.contains(t->serial()));
        }
    };
    host.frameSizeOf = [this](const QString &serial) {
        DeviceTile *t = m_tiles.value(serial);
        if (t && t->isConnected() && t->frameSize().isValid() && qsc::IDeviceManage::getInstance().getDevice(serial)) {
            return t->frameSize();
        }
        return QSize();
    };
    m_autoPanel = new AutomationPanel(host);
    connect(m_autoPanel, &AutomationPanel::message, this, [this](const QString &m) { statusBar()->showMessage(m, 6000); });
    m_autoDock = new QDockWidget(tr("Otomasyon"), this);
    m_autoDock->setObjectName("autoDock");
    m_autoDock->setWidget(m_autoPanel);
    m_autoDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
    m_autoDock->setMinimumWidth(380);
    addDockWidget(Qt::RightDockWidgetArea, m_autoDock);
    tabifyDockWidget(m_appDock, m_autoDock);
    m_autoDock->hide();
    connect(m_autoAction, &QAction::toggled, this, [this](bool on) {
        m_autoDock->setVisible(on);
        if (on) {
            m_autoDock->raise();
        }
    });
    connect(m_autoDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (!isMinimized() && !visible && m_autoDock->isHidden()) {
            m_autoAction->setChecked(false);
        }
    });

    m_statusLabel = new QLabel(this);
    statusBar()->addWidget(m_statusLabel, 1);
    // Recording indicator, visible from anywhere in the window.
    m_recLabel = new QLabel(tr("● KAYIT"), this);
    m_recLabel->setStyleSheet("color: #ff5050; font-weight: bold; padding: 0 8px; border: none;");
    m_recLabel->hide();
    statusBar()->addPermanentWidget(m_recLabel);
    connect(&InputSync::instance(), &InputSync::recordingChanged, m_recLabel, &QLabel::setVisible);
    updateStatus();
    relayout();
}

// ---- connecting -------------------------------------------------------------

void GridWindow::connectAllPhones()
{
    if (m_adb.isRuning()) {
        return;
    }
    // A manual scan also brings back phones the user removed and retries
    // phones that are in back-off after failed attempts.
    m_manualScan = true;
    m_userRemoved.clear();
    m_retryAt.clear();
    m_failCount.clear();
    m_statusLabel->setText(tr("Telefonlar aranıyor…"));
    m_adb.execute("", QStringList() << "devices");
}

void GridWindow::pollDevices()
{
    const PandaSettings &s = PandaSettings::instance();
    if ((!s.autoConnect() && !s.autoReconnect()) || m_adb.isRuning()) {
        return;
    }
    m_manualScan = false;
    m_adb.execute("", QStringList() << "devices");
}

bool GridWindow::shouldQueue(const QString &serial, const QStringList &adbSerials, bool manual) const
{
    if (qsc::IDeviceManage::getInstance().getDevice(serial) || serial == m_pendingSerial
        || m_connectQueue.contains(serial)) {
        return false;
    }
    // A phone switched to Wi-Fi is also still listed over USB: use one link only.
    const QString wireless = m_usbToWireless.value(serial);
    if (!wireless.isEmpty() && (adbSerials.contains(wireless) || qsc::IDeviceManage::getInstance().getDevice(wireless))) {
        return false;
    }
    if (manual || m_forceConnect.contains(serial)) {
        return true;
    }
    if (m_userRemoved.contains(serial)) {
        return false;
    }
    const bool known = m_tiles.contains(serial);
    if (known && !PandaSettings::instance().autoReconnect()) {
        return false;
    }
    if (!known && !PandaSettings::instance().autoConnect()) {
        return false;
    }
    const QDateTime retry = m_retryAt.value(serial);
    return !retry.isValid() || QDateTime::currentDateTime() >= retry;
}

void GridWindow::onAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT result)
{
    const bool manual = m_manualScan;
    if (result == qsc::AdbProcess::AER_ERROR_START || result == qsc::AdbProcess::AER_ERROR_MISSING_BINARY
        || result == qsc::AdbProcess::AER_ERROR_EXEC) {
        if (manual) {
            statusBar()->showMessage(tr("adb çalıştırılamadı: %1").arg(m_adb.getErrorOut().trimmed()), 8000);
        }
        updateStatus();
        return;
    }
    if (result != qsc::AdbProcess::AER_SUCCESS_EXEC) {
        return;
    }

    const QStringList serials = m_adb.getDevicesSerialFromStdOut();
    const int unauthorized = m_adb.getStdOut().count("unauthorized");
    int added = 0;
    for (const QString &serial : serials) {
        if (!shouldQueue(serial, serials, manual)) {
            continue;
        }
        m_connectQueue.append(serial);
        ensureTile(serial)->setConnected(true);
        ++added;
    }
    updateStatus();
    if (unauthorized > 0 && (manual || unauthorized != m_lastUnauthorized)) {
        statusBar()->showMessage(tr("%1 telefon izin bekliyor: telefonda \"USB hata ayıklamaya izin ver\" "
                                    "sorusunu onaylayın.").arg(unauthorized), 10000);
    } else if (manual && serials.isEmpty()) {
        statusBar()->showMessage(tr("adb hiçbir telefon bulamadı."), 5000);
    } else if (manual && added == 0) {
        statusBar()->showMessage(tr("Tüm telefonlar zaten bağlı."), 3000);
    }
    m_lastUnauthorized = unauthorized;
    connectNextInQueue();
}

void GridWindow::noteFailure(const QString &serial)
{
    // Back off 3 s, 6 s, 12 s … up to 60 s so a broken phone does not spin.
    const int n = ++m_failCount[serial];
    const int delay = qMin(60, 3 << qMin(n - 1, 5));
    m_retryAt.insert(serial, QDateTime::currentDateTime().addSecs(delay));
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
    const PandaSettings &ps = PandaSettings::instance();
    params.maxSize = static_cast<quint16>(ps.gridMaxSize());
    params.bitRate = static_cast<quint32>(ps.gridBitRateMbps()) * 1000000u;
    params.maxFps = static_cast<quint32>(ps.gridMaxFps());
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
        } else {
            noteFailure(serial);
            if (auto *tile = m_tiles.value(serial)) {
                tile->setConnected(false);
            }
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
        if (m_selectOnConnect.remove(serial)) {
            tile->setSelected(true);
        }
        m_forceConnect.remove(serial);
        m_failCount.remove(serial);
        m_retryAt.remove(serial);
    } else {
        noteFailure(serial);
        if (auto *tile = m_tiles.value(serial)) {
            tile->setConnected(false);
        }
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
    // Give the phone a moment (e.g. USB re-enumeration) before reconnecting.
    m_retryAt.insert(serial, QDateTime::currentDateTime().addSecs(2));
    if (serial == m_pendingSerial) {
        noteFailure(serial);
    }
    finishPending(serial);
    updateStatus();
}

// ---- Wi-Fi switch -----------------------------------------------------------

void GridWindow::switchSelectedToWireless()
{
    QStringList usb;
    for (const QString &serial : qAsConst(m_order)) {
        DeviceTile *t = m_tiles.value(serial);
        // Wireless serials look like "192.168.1.20:5555".
        if (t && t->isSelected() && !serial.contains(':') && !serial.startsWith("demo-")) {
            usb << serial;
        }
    }
    if (usb.isEmpty()) {
        statusBar()->showMessage(tr("Kablosuza geçirmek için USB ile bağlı en az bir telefon seçin."), 5000);
        return;
    }
    statusBar()->showMessage(tr("%1 telefon kablosuza geçiriliyor…").arg(usb.size()), 5000);
    for (const QString &serial : usb) {
        switchToWireless(serial);
    }
}

void GridWindow::switchToWireless(const QString &serial)
{
    // 1) read the Wi-Fi IP, 2) adb tcpip 5555, 3) adb connect ip:5555.
    auto *step = new qsc::AdbProcess(this);
    auto fail = [this, serial, step](const QString &why) {
        statusBar()->showMessage(tr("%1: kablosuza geçilemedi (%2)").arg(serial, why), 8000);
        step->deleteLater();
    };
    connect(step, &qsc::AdbProcess::adbProcessResult, this, [this, serial, step, fail](qsc::AdbProcess::ADB_EXEC_RESULT r) {
        if (r == qsc::AdbProcess::AER_SUCCESS_START) {
            return;
        }
        const QStringList args = step->arguments();
        if (r != qsc::AdbProcess::AER_SUCCESS_EXEC) {
            fail(step->getErrorOut().trimmed().isEmpty() ? tr("adb hatası") : step->getErrorOut().trimmed());
            return;
        }
        if (args.contains("wlan0")) {
            const QString ip = step->getDeviceIPFromStdOut();
            if (ip.isEmpty()) {
                fail(tr("Wi-Fi IP adresi alınamadı; telefon Wi-Fi'ye bağlı mı?"));
                return;
            }
            step->setProperty("ip", ip);
            step->execute(serial, {"tcpip", "5555"});
        } else if (args.contains("tcpip")) {
            // adbd restarts in TCP mode; give it a moment before connecting.
            QTimer::singleShot(2000, step, [step]() {
                step->execute("", {"connect", step->property("ip").toString() + ":5555"});
            });
        } else if (args.contains("connect")) {
            const QString addr = step->property("ip").toString() + ":5555";
            const QString out = step->getStdOut();
            if (!out.contains("connected to")) {
                fail(out.trimmed().isEmpty() ? tr("bağlanamadı") : out.trimmed());
                return;
            }
            m_usbToWireless.insert(serial, addr);
            m_forceConnect.insert(addr); // connect it even if auto connect is off
            DeviceTile *old = m_tiles.value(serial);
            if (old && old->isSelected()) {
                m_selectOnConnect.insert(addr);
            }
            // The USB session ended when adbd restarted; the same phone comes
            // back as a new tile over Wi-Fi.
            removeTile(serial);
            m_userRemoved.remove(serial);
            statusBar()->showMessage(tr("%1 kablosuza geçti: %2. USB kablosunu çıkarabilirsiniz.").arg(serial, addr), 8000);
            step->deleteLater();
            QTimer::singleShot(300, this, &GridWindow::pollDevicesNow);
        }
    });
    step->execute(serial, {"shell", "ip", "-f", "inet", "addr", "show", "wlan0"});
}

void GridWindow::pollDevicesNow()
{
    if (m_adb.isRuning()) {
        QTimer::singleShot(500, this, &GridWindow::pollDevicesNow);
        return;
    }
    m_manualScan = false;
    m_adb.execute("", QStringList() << "devices");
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
    // Removed by the user: auto connect leaves it alone until "Telefonları bağla".
    m_userRemoved.insert(serial);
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
