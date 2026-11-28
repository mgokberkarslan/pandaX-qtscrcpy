// pandaX: single main window that shows every connected phone as a live tile.
// New file (not part of upstream QtScrcpy). Layout follows the approved
// mockup: left rail, one top bar, the grid, a side drawer, a status footer.
#include <QAbstractButton>
#include <QApplication>
#include <QButtonGroup>
#include <QShortcut>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRubberBand>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QThread>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <climits>
#include <cmath>
#include <functional>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <psapi.h>
#endif

#include "actionmenu.h"
#include "adblocator.h"
#include "appmanagerpanel.h"
#include "automationpanel.h"
#include "bigview.h"
#include "config.h"
#include "devicetile.h"
#include "gridwindow.h"
#include "pandasettings.h"
#include "pxlog.h"
#include "pxstyle.h"
#include "settingspanel.h"
#include "../groupcontroller/inputsync.h"

namespace {
GridWindow *g_gridWindow = nullptr;

constexpr int kSpacing = 16;
constexpr int kMinTileWidth = 100;
constexpr int kMaxTileWidth = 480;
constexpr int kBaseTileWidth = 180; // = %100 zoom
constexpr int kConnectTimeoutMs = 20000;
constexpr int kAdbTimeoutMs = 10000;

QString resolveServerPath()
{
    QString path = QString::fromLocal8Bit(qgetenv("QTSCRCPY_SERVER_PATH"));
    if (path.isEmpty() || !QFileInfo(path).isFile()) {
        path = QCoreApplication::applicationDirPath() + "/scrcpy-server";
    }
    return path;
}

QString screenshotDir()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/pandaX";
    QDir().mkpath(dir);
    return dir;
}

QLabel *chip(QWidget *parent)
{
    auto *l = new QLabel(parent);
    l->setObjectName("chip");
    l->setTextFormat(Qt::RichText);
    return l;
}
} // namespace

GridWindow::GridWindow(QWidget *settingsWindow, QWidget *parent)
    : QMainWindow(parent), m_settingsWindow(settingsWindow)
{
    g_gridWindow = this;
    setWindowTitle("pandaX");
    PxLog::write(QString("---- pandaX start, folder %1, other adb running: %2")
                     .arg(QCoreApplication::applicationDirPath(),
                          AdbLocator::usingForeignAdb() ? AdbLocator::chosenPath() : QString("none")));
    InputSync::instance().setEnabled(true); // sync is always on
    buildUi();
    restoreUiState();
    buildShortcuts();

    auto &dm = qsc::IDeviceManage::getInstance();
    connect(&dm, &qsc::IDeviceManage::deviceConnected, this, &GridWindow::onDeviceConnected);
    connect(&dm, &qsc::IDeviceManage::deviceDisconnected, this, &GridWindow::onDeviceDisconnected);
    connect(&m_adb, &qsc::AdbProcess::adbProcessResult, this, &GridWindow::onAdbResult);

    m_adbWatchdog.setSingleShot(true);
    connect(&m_adbWatchdog, &QTimer::timeout, this, &GridWindow::onAdbTimeout);
    m_pendingTimeout.setSingleShot(true);
    connect(&m_pendingTimeout, &QTimer::timeout, this, [this]() {
        qWarning() << "connection timed out:" << m_pendingSerial;
        PxLog::write("connect timed out: " + m_pendingSerial);
        finishPending(m_pendingSerial);
    });

    // Developer aid: PANDAX_DEMO_TILES=N adds N placeholder tiles so the grid
    // layout can be checked without phones attached.
    const int demoTiles = qEnvironmentVariableIntValue("PANDAX_DEMO_TILES");
    // Mixed states so every look can be checked: mostly "connected" (no video),
    // some connecting, some disconnected.
    for (int i = 0; i < demoTiles; ++i) {
        DeviceTile *tile = ensureTile(QString("demo-%1").arg(i + 1, 2, 10, QChar('0')));
        tile->setState(i % 7 == 3 ? DeviceTile::State::Disconnected
                                  : i % 9 == 5 ? DeviceTile::State::Connecting : DeviceTile::State::Connected);
    }
    updateStatus();

    // Connect the phones that are already plugged in - only when auto connect
    // is on; otherwise nothing is touched until "Telefon bağla".
    if (PandaSettings::instance().autoConnect()) {
        QTimer::singleShot(500, this, &GridWindow::connectAllPhones);
    } else {
        QTimer::singleShot(500, this, [this]() {
            statusBar()->showMessage(tr("Otomatik bağlanma kapalı: telefonları bağlamak için \"Telefon bağla\"ya basın."), 8000);
        });
    }
    m_pollTimer.setInterval(3000);
    connect(&m_pollTimer, &QTimer::timeout, this, &GridWindow::pollDevices);
    m_pollTimer.start();

    // Diagnostics: a 100 ms timer that fires late means the window is blocked.
    // Every 5 s log the longest pause and the incoming frame rate (always during
    // the first minute, later only when the window was stuck > 250 ms).
    m_lagClock.start();
    m_lagWindow.start();
    m_lagTimer.setInterval(100);
    connect(&m_lagTimer, &QTimer::timeout, this, [this]() {
        m_lagMax = qMax(m_lagMax, m_lagClock.restart() - 100);
        if (m_lagWindow.elapsed() < 5000) {
            return;
        }
        const quint64 frames = DeviceTile::framesReceived();
        const double fps = (frames - m_lagFrames) * 1000.0 / m_lagWindow.elapsed();
        int live = 0;
        for (auto *t : qAsConst(m_tiles)) {
            live += t->state() == DeviceTile::State::Connected ? 1 : 0;
        }
        if (m_lagLogs < 12 || m_lagMax > 250) {
            PxLog::write(QString("ui: longest pause %1 ms, frames %2/s, live tiles %3")
                             .arg(m_lagMax).arg(fps, 0, 'f', 0).arg(live));
            ++m_lagLogs;
        }
        m_lagFrames = frames;
        m_lagMax = 0;
        m_lagWindow.restart();
    });
    m_lagTimer.start();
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

// ---- ui ----------------------------------------------------------------------------

void GridWindow::buildUi()
{
    setStyleSheet(px::windowStyleSheet());
    QFont f("Segoe UI");
    f.setPixelSize(13);
    setFont(f);

    // Panels that live in the side drawer.
    m_appPanel = new AppManagerPanel([this]() { return phonesFor(selectedSerials()); });
    connect(m_appPanel, &AppManagerPanel::message, this, [this](const QString &m) { statusBar()->showMessage(m, 5000); });

    AutomationPanel::Host host;
    host.selectedSerials = [this]() { return selectedSerials(); };
    host.allSerials = [this]() { return m_order; };
    host.selectSerials = [this](const QStringList &serials) { selectOnly(serials); };
    host.frameSizeOf = [this](const QString &serial) {
        DeviceTile *t = m_tiles.value(serial);
        if (t && t->state() == DeviceTile::State::Connected && t->frameSize().isValid()
            && qsc::IDeviceManage::getInstance().getDevice(serial)) {
            return t->frameSize();
        }
        return QSize();
    };
    m_autoPanel = new AutomationPanel(host, this);
    m_autoPanel->hide(); // only its pages are shown, in the drawer
    connect(m_autoPanel, &AutomationPanel::message, this, [this](const QString &m) { statusBar()->showMessage(m, 6000); });
    connect(m_autoPanel, &AutomationPanel::groupsChanged, this, &GridWindow::refreshGroupFilter);

    m_settingsPanel = new SettingsPanel(m_settingsWindow);
    connect(m_settingsPanel, &SettingsPanel::settingsSaved, this, [this]() {
        m_appPanel->applySettings();
        updateFooter();
        statusBar()->showMessage(tr("Ayarlar kaydedildi."), 3000);
    });
    // Apply the screen setting to phones that are already connected.
    connect(m_settingsPanel, &SettingsPanel::keepScreenOffChanged, this, [this](bool off) {
        int n = 0;
        for (const QString &serial : qAsConst(m_order)) {
            if (auto dev = qsc::IDeviceManage::getInstance().getDevice(serial)) {
                dev->setDisplayPower(!off);
                ++n;
            }
        }
        statusBar()->showMessage(off ? tr("Telefon ekranları kapatıldı (%1 telefon).").arg(n)
                                     : tr("Telefon ekranları açıldı (%1 telefon).").arg(n), 4000);
    });

    auto *root = new QWidget(this);
    root->setObjectName("root");
    auto *rl = new QHBoxLayout(root);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->setSpacing(0);
    rl->addWidget(buildRail());

    auto *column = new QWidget(root);
    auto *cl = new QVBoxLayout(column);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);
    cl->addWidget(buildTopBar());

    auto *content = new QWidget(column);
    content->setObjectName("content");
    auto *hl = new QHBoxLayout(content);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->setSpacing(0);

    auto *gridColumn = new QWidget(content);
    auto *gl = new QVBoxLayout(gridColumn);
    gl->setContentsMargins(0, 0, 0, 0);
    gl->setSpacing(0);
    gl->addWidget(buildSubBar());

    m_gridArea = new QWidget(gridColumn);
    auto *al = new QVBoxLayout(m_gridArea);
    al->setContentsMargins(0, 0, 0, 0);
    m_scroll = new QScrollArea(m_gridArea);
    m_scroll->setWidgetResizable(false);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_container = new QWidget();
    m_container->setObjectName("gridContainer");
    m_container->setStyleSheet("#gridContainer { background: #0F1114; }");
    m_container->installEventFilter(this);
    m_scroll->setWidget(m_container);
    m_scroll->viewport()->installEventFilter(this);
    al->addWidget(m_scroll);
    gl->addWidget(m_gridArea, 1);
    hl->addWidget(gridColumn, 1);
    hl->addWidget(buildDrawer());
    cl->addWidget(content, 1);
    rl->addWidget(column, 1);
    setCentralWidget(root);

    m_emptyHint = new QLabel(m_container);
    m_emptyHint->setAlignment(Qt::AlignCenter);
    m_emptyHint->setWordWrap(true);
    m_emptyHint->setStyleSheet("color: #8C939E; font-size: 15px;");

    m_band = new QRubberBand(QRubberBand::Rectangle, m_container);
    m_band->setStyleSheet("background: rgba(91,141,239,0.16); border: 1px solid #6E9BFF;");

    m_bigView = new BigView(m_gridArea);
    connect(m_bigView, &BigView::navigateRequested, this, &GridWindow::navigateBigView);
    connect(m_bigView, &BigView::actionTriggered, this, [this](const QString &id) {
        runAction(id, targetsFor(m_bigView->serial()));
    });
    connect(m_bigView, &BigView::textSubmitted, this, [this](const QString &text) {
        sendText(text, targetsFor(m_bigView->serial()));
    });

    buildFooter();
    setAcceptDrops(true);
    m_scroll->setFocus(); // not the search box
    showPanel(Panel::None);
    refreshGroupFilter();
    updateStatus();
    relayout();
}

QWidget *GridWindow::buildRail()
{
    auto *rail = new QFrame(this);
    rail->setObjectName("rail");
    rail->setFixedWidth(76);
    auto *l = new QVBoxLayout(rail);
    l->setContentsMargins(6, 14, 6, 14);
    l->setSpacing(6);
    auto *logo = new QLabel("pX", rail);
    logo->setObjectName("logo");
    logo->setFixedSize(40, 40);
    logo->setAlignment(Qt::AlignCenter);
    l->addWidget(logo, 0, Qt::AlignHCenter);
    l->addSpacing(12);

    auto add = [this, rail, l](Panel p, ushort glyph, const QString &text) {
        auto *b = new QToolButton(rail);
        b->setObjectName("railBtn");
        b->setText(text);
        b->setIcon(px::icon(glyph, 20, QColor(px::kMuted)));
        b->setIconSize(QSize(20, 20));
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setCheckable(true);
        b->setFixedSize(64, 58);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        // Clicking the open panel's button again closes the panel.
        connect(b, &QToolButton::clicked, this, [this, p]() { showPanel(p == Panel::None || m_panel == p ? Panel::None : p); });
        m_railButtons.insert(p, b);
        l->addWidget(b, 0, Qt::AlignHCenter);
    };
    add(Panel::None, px::fa::Grid, tr("Cihazlar"));
    add(Panel::Groups, px::fa::Tags, tr("Gruplar"));
    add(Panel::Apps, px::fa::Download, tr("Uygulama"));
    add(Panel::Automation, px::fa::Bolt, tr("Otomasyon"));
    l->addStretch(1);
    add(Panel::Settings, px::fa::Cog, tr("Ayarlar"));
    return rail;
}

QWidget *GridWindow::buildTopBar()
{
    auto *bar = new QFrame(this);
    bar->setObjectName("topBar");
    auto *l = new QHBoxLayout(bar);
    l->setContentsMargins(20, 10, 20, 10);
    l->setSpacing(12);

    auto *title = new QLabel(tr("Cihazlar"), bar);
    title->setObjectName("pageTitle");
    l->addWidget(title);
    m_chipTotal = chip(bar);
    m_chipOn = chip(bar);
    m_chipOff = chip(bar);
    m_chipSel = chip(bar);
    m_chipSel->setStyleSheet("background: #23334F; color: #BFD3FF; border-radius: 11px; padding: 3px 10px;");
    // Clicking "N kopuk" shows only the phones with a problem.
    m_chipOff->setCursor(Qt::PointingHandCursor);
    m_chipOff->setToolTip(tr("Sadece sorunlu telefonları göster"));
    m_chipOff->installEventFilter(this);
    l->addWidget(m_chipTotal);
    l->addWidget(m_chipOn);
    l->addWidget(m_chipOff);
    l->addWidget(m_chipSel);
    l->addSpacing(6);

    // Connection filter
    auto *seg = new QFrame(bar);
    seg->setObjectName("segment");
    auto *sl = new QHBoxLayout(seg);
    sl->setContentsMargins(3, 3, 3, 3);
    sl->setSpacing(2);
    m_filterGroup = new QButtonGroup(this);
    m_filterGroup->setExclusive(true);
    const QList<QPair<QString, QString>> filters = {
        {"all", tr("Tümü")}, {"usb", tr("USB")}, {"wifi", tr("Wi-Fi")}, {"problem", tr("Sorunlu")}};
    for (const auto &f : filters) {
        auto *b = new QToolButton(seg);
        b->setText(f.second);
        b->setCheckable(true);
        b->setChecked(f.first == "all");
        b->setFocusPolicy(Qt::NoFocus);
        b->setCursor(Qt::PointingHandCursor);
        const QString key = f.first;
        b->setProperty("filterKey", key);
        connect(b, &QToolButton::clicked, this, [this, key]() {
            m_filter = key;
            PandaSettings::instance().setUiFilter(key);
            relayout();
        });
        m_filterGroup->addButton(b);
        sl->addWidget(b);
    }
    l->addWidget(seg);

    m_search = new QLineEdit(bar);
    m_search->setPlaceholderText(tr("Telefon ara (ad, numara)"));
    m_search->setClearButtonEnabled(true);
    m_search->addAction(px::icon(px::fa::Search, 13, QColor(px::kMuted)), QLineEdit::LeadingPosition);
    m_search->setMinimumWidth(150);
    m_search->setMaximumWidth(260);
    connect(m_search, &QLineEdit::textChanged, this, [this]() { relayout(); });
    l->addWidget(m_search, 1);
    l->addStretch(1);

    // Zoom: Ctrl + wheel does the same.
    auto *zoom = new QFrame(bar);
    zoom->setObjectName("zoomBox");
    zoom->setToolTip(tr("Karo boyutu - Ctrl + fare tekerleği ya da touchpad'de iki parmakla da değişir"));
    auto *zl = new QHBoxLayout(zoom);
    zl->setContentsMargins(4, 2, 4, 2);
    zl->setSpacing(2);
    auto *minus = new QToolButton(zoom);
    minus->setText(QStringLiteral("−"));
    minus->setToolTip(tr("Karoları küçült"));
    connect(minus, &QToolButton::clicked, this, [this]() { setZoom(qRound(m_tileWidth / 1.12)); });
    m_zoomLabel = new QLabel(zoom);
    m_zoomLabel->setMinimumWidth(44);
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    m_zoomLabel->setStyleSheet("color: #C6CBD2; font-size: 12px;");
    auto *plus = new QToolButton(zoom);
    plus->setText("+");
    plus->setToolTip(tr("Karoları büyüt"));
    connect(plus, &QToolButton::clicked, this, [this]() { setZoom(qRound(m_tileWidth * 1.12)); });
    zl->addWidget(minus);
    zl->addWidget(m_zoomLabel);
    zl->addWidget(plus);
    l->addWidget(zoom);

    auto *connectBtn = new QPushButton(tr("Telefon bağla"), bar);
    connectBtn->setObjectName("accentBtn");
    connectBtn->setIcon(px::icon(px::fa::Plus, 13, Qt::white));
    connectBtn->setCursor(Qt::PointingHandCursor);
    connectBtn->setToolTip(tr("USB / kablosuz bağlı tüm telefonları bulup ızgaraya ekler"));
    connect(connectBtn, &QPushButton::clicked, this, &GridWindow::connectAllPhones);
    l->addWidget(connectBtn);
    return bar;
}

QWidget *GridWindow::buildSubBar()
{
    auto *bar = new QWidget(this);
    bar->setStyleSheet("background: #0F1114;");
    auto *l = new QHBoxLayout(bar);
    l->setContentsMargins(20, 12, 20, 4);
    l->setSpacing(10);
    m_selectAllBtn = new QPushButton(tr("Tümünü seç"), bar);
    m_selectAllBtn->setCursor(Qt::PointingHandCursor);
    connect(m_selectAllBtn, &QPushButton::clicked, this, [this]() {
        QStringList visible;
        bool allSelected = true;
        for (const QString &s : qAsConst(m_order)) {
            DeviceTile *t = m_tiles.value(s);
            if (t && !t->isHidden()) {
                visible << s;
                allSelected = allSelected && t->isSelected();
            }
        }
        selectOnly(allSelected ? QStringList() : visible);
    });
    l->addWidget(m_selectAllBtn);
    auto *gl = new QLabel(tr("Grup:"), bar);
    gl->setStyleSheet("color: #A1A8B3;");
    l->addWidget(gl);
    m_groupFilter = new QComboBox(bar);
    m_groupFilter->setMinimumWidth(170);
    m_groupFilter->setToolTip(tr("Izgarada sadece bu gruptaki telefonları göster"));
    connect(m_groupFilter, QOverload<int>::of(&QComboBox::activated), this, [this]() {
        PandaSettings::instance().setUiGroup(m_groupFilter->currentData().toString()); // user's choice only
    });
    connect(m_groupFilter, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { relayout(); });
    l->addWidget(m_groupFilter);
    l->addStretch(1);
    return bar;
}

QWidget *GridWindow::buildDrawer()
{
    m_drawer = new QFrame(this);
    m_drawer->setObjectName("drawer");
    m_drawer->setFixedWidth(380);
    auto *l = new QVBoxLayout(m_drawer);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    auto *head = new QWidget(m_drawer);
    head->setStyleSheet("border-bottom: 1px solid #23282F;");
    auto *hl = new QHBoxLayout(head);
    hl->setContentsMargins(18, 12, 12, 12);
    m_drawerTitle = new QLabel(head);
    m_drawerTitle->setObjectName("drawerTitle");
    m_drawerTitle->setStyleSheet("border: none; font-size: 15px; font-weight: 600;");
    auto *close = new QToolButton(head);
    close->setAutoRaise(true);
    close->setStyleSheet("border: none;");
    close->setIcon(px::icon(px::fa::Times, 15, QColor(px::kMuted)));
    close->setToolTip(tr("Paneli kapat"));
    connect(close, &QToolButton::clicked, this, [this]() { showPanel(Panel::None); });
    hl->addWidget(m_drawerTitle, 1);
    hl->addWidget(close);
    l->addWidget(head);

    m_drawerStack = new QStackedWidget(m_drawer);
    m_drawerStack->addWidget(m_autoPanel->groupsPage());     // 0
    m_drawerStack->addWidget(m_appPanel);                    // 1
    m_drawerStack->addWidget(m_autoPanel->automationPage()); // 2
    m_drawerStack->addWidget(m_settingsPanel);               // 3
    l->addWidget(m_drawerStack, 1);
    return m_drawer;
}

void GridWindow::buildFooter()
{
    m_adbLabel = new QLabel(this);
    m_autoLabel = new QLabel(this);
    statusBar()->addWidget(m_adbLabel);
    statusBar()->addWidget(m_autoLabel);
    statusBar()->setSizeGripEnabled(false);

    m_recLabel = new QLabel(tr("● KAYIT"), this);
    m_recLabel->setStyleSheet("color: #FF5A5A; font-weight: bold;");
    m_recLabel->hide();
    statusBar()->addPermanentWidget(m_recLabel);
    connect(&InputSync::instance(), &InputSync::recordingChanged, m_recLabel, &QLabel::setVisible);
    m_resLabel = new QLabel(this);
    statusBar()->addPermanentWidget(m_resLabel);

    m_resClock.start();
    m_resTimer.setInterval(2000);
    connect(&m_resTimer, &QTimer::timeout, this, &GridWindow::updateFooter);
    m_resTimer.start();
    updateFooter();
}

void GridWindow::updateFooter()
{
    switch (m_adbState) {
    case AdbState::Unknown:
        m_adbLabel->setText(tr("adb kontrol ediliyor…"));
        break;
    case AdbState::Ok:
        m_adbLabel->setText(AdbLocator::usingForeignAdb() ? tr("adb hazır (başka bir programın adb sunucusu da çalışıyor)")
                                                          : tr("adb hazır"));
        break;
    case AdbState::Failed:
        m_adbLabel->setText(tr("adb çalışmıyor"));
        break;
    case AdbState::NotResponding:
        m_adbLabel->setText(tr("adb yanıt vermiyor"));
        break;
    }
    m_adbLabel->setToolTip(tr("Kullanılan adb: program klasöründeki adb.exe%1\nTanı kaydı: %2")
                               .arg(AdbLocator::usingForeignAdb() ? tr("\nÇalışan diğer adb: %1").arg(AdbLocator::chosenPath())
                                                                  : QString(),
                                    QDir::toNativeSeparators(PxLog::filePath())));
    m_autoLabel->setText(PandaSettings::instance().autoConnect() ? tr("Otomatik bağlanma açık")
                                                                  : tr("Otomatik bağlanma kapalı"));
#ifdef Q_OS_WIN
    // This process's memory and CPU share (all cores = 100%).
    PROCESS_MEMORY_COUNTERS pmc;
    QString mem = QStringLiteral("—");
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        mem = QString::number(pmc.WorkingSetSize / (1024 * 1024)) + " MB";
    }
    FILETIME c, e, k, u;
    QString cpu = QStringLiteral("—");
    if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) {
        const qint64 now100ns = ((qint64(k.dwHighDateTime) << 32) | k.dwLowDateTime) + ((qint64(u.dwHighDateTime) << 32) | u.dwLowDateTime);
        const qint64 wallMs = m_resClock.restart();
        if (m_lastCpu100ns > 0 && wallMs > 0) {
            const double pct = (now100ns - m_lastCpu100ns) / 10000.0 / wallMs / QThread::idealThreadCount() * 100.0;
            cpu = QString("%%1").arg(qRound(pct));
        }
        m_lastCpu100ns = now100ns;
    }
    m_resLabel->setText(tr("Bellek %1 · CPU %2").arg(mem, cpu));
#else
    m_resLabel->clear();
#endif
}

void GridWindow::showPanel(Panel panel)
{
    m_panel = panel;
    // "Cihazlar" is highlighted when no panel is open; icons follow the checked colour.
    const QMap<Panel, ushort> glyphs = {{Panel::None, px::fa::Grid},
                                        {Panel::Groups, px::fa::Tags},
                                        {Panel::Apps, px::fa::Download},
                                        {Panel::Automation, px::fa::Bolt},
                                        {Panel::Settings, px::fa::Cog}};
    for (auto it = m_railButtons.cbegin(); it != m_railButtons.cend(); ++it) {
        it.value()->setChecked(it.key() == panel);
        it.value()->setIcon(px::icon(glyphs.value(it.key()), 20, QColor(it.key() == panel ? "#BFD3FF" : px::kMuted)));
    }

    m_drawer->setVisible(panel != Panel::None);
    switch (panel) {
    case Panel::Groups:
        m_drawerTitle->setText(tr("Gruplar"));
        m_autoPanel->refreshGroups();
        m_drawerStack->setCurrentIndex(0);
        break;
    case Panel::Apps:
        m_drawerTitle->setText(tr("Uygulama yönetimi"));
        m_drawerStack->setCurrentIndex(1);
        break;
    case Panel::Automation:
        m_drawerTitle->setText(tr("Otomasyon"));
        m_autoPanel->refreshMacros();
        m_drawerStack->setCurrentIndex(2);
        break;
    case Panel::Settings:
        m_drawerTitle->setText(tr("Ayarlar"));
        m_settingsPanel->load();
        m_drawerStack->setCurrentIndex(3);
        break;
    case Panel::None:
        break;
    }
}

void GridWindow::refreshGroupFilter()
{
    const QString current = m_groupFilter->currentData().toString();
    const QSignalBlocker block(m_groupFilter);
    m_groupFilter->clear();
    m_groupFilter->addItem(tr("Tüm telefonlar"), QString());
    const auto groups = PandaSettings::instance().groups();
    for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
        m_groupFilter->addItem(tr("%1 (%2)").arg(it.key()).arg(it.value().size()), it.key());
    }
    m_groupFilter->setCurrentIndex(qMax(0, m_groupFilter->findData(current)));
    relayout();
}

void GridWindow::updateStatus()
{
    int on = 0;
    int sel = 0;
    for (auto *t : qAsConst(m_tiles)) {
        on += t->state() == DeviceTile::State::Connected ? 1 : 0;
        sel += t->isSelected() ? 1 : 0;
    }
    const int total = m_tiles.size();
    m_chipTotal->setText(tr("%1 telefon").arg(total));
    m_chipOn->setText(QString("<span style='color:%1'>●</span> %2").arg(px::kOk, tr("%1 bağlı").arg(on)));
    m_chipOff->setText(QString("<span style='color:%1'>●</span> %2").arg(px::kWarn, tr("%1 kopuk").arg(total - on)));
    m_chipSel->setText(tr("%1 seçili").arg(sel));
    m_chipSel->setVisible(sel > 0);
    m_selectAllBtn->setText(sel > 0 && sel == total ? tr("Seçimi kaldır") : tr("Tümünü seç"));

    if (m_bigView && m_bigView->isOpen()) {
        DeviceTile *t = m_tiles.value(m_bigView->serial());
        m_bigView->setSelectedOthers(t && t->isSelected() ? sel - 1 : 0);
    }
}

// ---- connecting -----------------------------------------------------------------------

void GridWindow::connectAllPhones()
{
    if (m_adb.isRuning()) {
        return;
    }
    // A manual scan also brings back phones the user disconnected and retries
    // phones that are in back-off after failed attempts.
    m_manualScan = true;
    m_userRemoved.clear();
    m_retryAt.clear();
    m_failCount.clear();
    statusBar()->showMessage(tr("Telefonlar aranıyor…"), 3000);
    runDeviceScan();
}

void GridWindow::pollDevices()
{
    const PandaSettings &s = PandaSettings::instance();
    if ((!s.autoConnect() && !s.autoReconnect()) || m_adb.isRuning()) {
        return;
    }
    m_manualScan = false;
    runDeviceScan();
}

void GridWindow::pollDevicesNow()
{
    if (m_adb.isRuning()) {
        QTimer::singleShot(500, this, &GridWindow::pollDevicesNow);
        return;
    }
    m_manualScan = false;
    runDeviceScan();
}

void GridWindow::runDeviceScan()
{
    // `adb devices` normally answers in well under a second. If it hangs (e.g.
    // two adb versions fighting over the server) kill it, so scanning never
    // stops for good and the user is told why.
    m_adbWatchdog.start(kAdbTimeoutMs);
    m_adb.execute("", QStringList() << "devices");
}

void GridWindow::onAdbTimeout()
{
    if (!m_adb.isRuning()) {
        return;
    }
    m_adbState = AdbState::NotResponding;
    PxLog::write(QString("adb devices: no answer in %1 s, killed").arg(kAdbTimeoutMs / 1000));
    m_adb.kill();
    statusBar()->showMessage(tr("adb yanıt vermiyor. Başka bir program (ör. Panda) adb'yi kullanıyor olabilir; "
                                "pandaX'i kapatıp yeniden açmayı deneyin."), 10000);
    updateFooter();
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
    if (result == qsc::AdbProcess::AER_SUCCESS_START) {
        return;
    }
    m_adbWatchdog.stop();
    {
        // Diagnostics: what adb said (serials only - no phone content).
        const QString out = m_adb.getStdOut().simplified();
        const QString err = m_adb.getErrorOut().simplified();
        if (result != qsc::AdbProcess::AER_SUCCESS_EXEC || out != m_lastAdbOut || !err.isEmpty()) {
            PxLog::write(QString("adb devices (%1) result=%2 found=%3 stdout=[%4] stderr=[%5]")
                             .arg(manual ? "manual" : "auto")
                             .arg(int(result))
                             .arg(m_adb.getDevicesSerialFromStdOut().size())
                             .arg(out.left(600), err.left(300)));
            m_lastAdbOut = out;
        }
    }
    if (result == qsc::AdbProcess::AER_ERROR_START || result == qsc::AdbProcess::AER_ERROR_MISSING_BINARY
        || result == qsc::AdbProcess::AER_ERROR_EXEC) {
        if (m_adbState != AdbState::NotResponding) {
            m_adbState = AdbState::Failed;
            if (manual) {
                statusBar()->showMessage(tr("adb çalıştırılamadı: %1").arg(m_adb.getErrorOut().trimmed()), 8000);
            }
        }
        updateFooter();
        return;
    }
    if (result != qsc::AdbProcess::AER_SUCCESS_EXEC) {
        return;
    }
    m_adbState = AdbState::Ok;
    updateFooter();

    const QStringList serials = m_adb.getDevicesSerialFromStdOut();
    const int unauthorized = m_adb.getStdOut().count("unauthorized");
    int added = 0;
    for (const QString &serial : serials) {
        if (!shouldQueue(serial, serials, manual)) {
            continue;
        }
        m_connectQueue.append(serial);
        ensureTile(serial)->setState(DeviceTile::State::Connecting);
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

void GridWindow::reconnect(const QString &serial)
{
    m_userRemoved.remove(serial);
    m_retryAt.remove(serial);
    m_failCount.remove(serial);
    if (DeviceTile *t = m_tiles.value(serial)) {
        t->setState(DeviceTile::State::Connecting);
    }
    if (!m_connectQueue.contains(serial) && serial != m_pendingSerial
        && !qsc::IDeviceManage::getInstance().getDevice(serial)) {
        m_connectQueue.append(serial);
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
    params.recordPath = screenshotDir(); // used by "Ekran görüntüsü al"; recording stays off
    const PandaSettings &ps = PandaSettings::instance();
    params.maxSize = static_cast<quint16>(ps.gridMaxSize());
    params.bitRate = static_cast<quint32>(ps.gridBitRateMbps()) * 1000000u;
    params.maxFps = static_cast<quint32>(ps.gridMaxFps());
    params.display = true;
    params.useReverse = true;
    // "Telefon ekranını kapalı tut": screen off while mirrored, and keep the phone
    // awake while charging so it does not lock and turn the stream black.
    params.closeScreen = ps.keepScreenOff();
    params.stayAwake = ps.keepScreenOff();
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
            PxLog::write("connect start: " + serial);
            m_pendingSerial = serial;
            m_pendingTimeout.start(kConnectTimeoutMs);
        } else {
            PxLog::write("connect could not start: " + serial);
            noteFailure(serial);
            if (auto *tile = m_tiles.value(serial)) {
                tile->setState(DeviceTile::State::Disconnected);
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
    PxLog::write(QString("connect %1: %2 (%3)").arg(success ? "ok" : "FAILED", serial, deviceName));
    if (success) {
        DeviceTile *tile = ensureTile(serial);
        tile->setState(DeviceTile::State::Connecting); // becomes Connected with the first frame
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
            tile->setState(DeviceTile::State::Disconnected);
        }
    }
    finishPending(serial);
    updateStatus();
}

void GridWindow::onDeviceDisconnected(const QString &serial)
{
    PxLog::write("disconnected: " + serial);
    if (m_bigView->isOpen() && m_bigView->serial() == serial) {
        m_bigView->closeView();
    }
    if (auto *tile = m_tiles.value(serial)) {
        if (auto device = qsc::IDeviceManage::getInstance().getDevice(serial)) {
            device->deRegisterDeviceObserver(tile);
        }
        tile->setState(DeviceTile::State::Disconnected);
    }
    // Give the phone a moment (e.g. USB re-enumeration) before reconnecting.
    m_retryAt.insert(serial, QDateTime::currentDateTime().addSecs(2));
    if (serial == m_pendingSerial) {
        noteFailure(serial);
    }
    finishPending(serial);
    updateStatus();
    relayout(); // the "Sorunlu" filter may now include it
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

// ---- tiles, layout, selection -------------------------------------------------------------

DeviceTile *GridWindow::ensureTile(const QString &serial)
{
    if (auto *tile = m_tiles.value(serial)) {
        return tile;
    }
    auto *tile = new DeviceTile(serial, m_container);
    connect(tile, &DeviceTile::frameSizeChanged, this, [this]() { relayout(); });
    connect(tile, &DeviceTile::bigViewRequested, this, &GridWindow::openBigView);
    connect(tile, &DeviceTile::contextMenuRequested, this, &GridWindow::showContextMenu);
    connect(tile, &DeviceTile::reconnectRequested, this, &GridWindow::reconnect);
    connect(tile, &DeviceTile::selectionChanged, this, [this]() { updateStatus(); });
    connect(tile, &DeviceTile::ctrlPressed, this, [this](const QString &s, const QPoint &g) { beginBand(g, s); });
    connect(tile, &DeviceTile::ctrlDragged, this, &GridWindow::updateBand);
    connect(tile, &DeviceTile::ctrlReleased, this, &GridWindow::endBand);
    connect(tile, &DeviceTile::zoomRequested, this, &GridWindow::zoomBy);
    connect(tile, &DeviceTile::filesDropped, this, [this](const QString &s, const QStringList &files) {
        runFiles(phonesFor(targetsFor(s)), files);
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
    if (m_bigView->isOpen() && m_bigView->serial() == serial) {
        m_bigView->closeView();
    }
    m_connectQueue.removeAll(serial);
    // Disconnected by the user: auto connect leaves it alone until "Telefon bağla".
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

bool GridWindow::tilePassesFilter(DeviceTile *tile) const
{
    if (m_filter == "usb" && tile->connectionType() != "USB") {
        return false;
    }
    if (m_filter == "wifi" && tile->connectionType() != "Wi-Fi") {
        return false;
    }
    if (m_filter == "problem" && tile->state() == DeviceTile::State::Connected) {
        return false;
    }
    const QString q = m_search ? m_search->text().trimmed() : QString();
    if (!q.isEmpty() && !tile->displayName().contains(q, Qt::CaseInsensitive)
        && !tile->serial().contains(q, Qt::CaseInsensitive) && !tile->numberText().contains(q)) {
        return false;
    }
    const QString group = m_groupFilter ? m_groupFilter->currentData().toString() : QString();
    if (!group.isEmpty() && !PandaSettings::instance().groups().value(group).contains(tile->serial())) {
        return false;
    }
    return true;
}

void GridWindow::relayout()
{
    if (!m_scroll || !m_container) {
        return;
    }
    // Reserve the scroll bar's width up front so tiles never jump when it appears.
    const int viewW = m_scroll->width() - m_scroll->verticalScrollBar()->sizeHint().width();
    const int viewH = m_scroll->viewport()->height();
    if (m_zoomLabel) {
        m_zoomLabel->setText(QString("%%1").arg(qRound(100.0 * m_tileWidth / kBaseTileWidth)));
    }

    int x = kSpacing + 4;
    int y = 8;
    int rowH = 0;
    int shown = 0;
    for (int i = 0; i < m_order.size(); ++i) {
        DeviceTile *tile = m_tiles.value(m_order[i]);
        if (!tile) {
            continue;
        }
        tile->setNumber(i + 1);
        if (!tilePassesFilter(tile)) {
            tile->hide();
            continue;
        }
        tile->setVideoWidth(m_tileWidth);
        if (x > kSpacing + 4 && x + tile->width() + kSpacing > viewW) {
            x = kSpacing + 4;
            y += rowH + kSpacing;
            rowH = 0;
        }
        tile->move(x, y);
        tile->show();
        x += tile->width() + kSpacing;
        rowH = qMax(rowH, tile->height());
        ++shown;
    }

    m_emptyHint->setVisible(shown == 0);
    if (shown == 0) {
        m_emptyHint->setText(m_order.isEmpty()
                                 ? tr("Bağlı telefon yok.\n\nTelefonu USB ile bağlayın, USB hata ayıklamayı açın ve "
                                      "telefonda çıkan izni onaylayın. Sonra \"Telefon bağla\"ya basın.")
                                 : tr("Filtreye uyan telefon yok."));
        m_container->resize(viewW, viewH);
        m_emptyHint->setGeometry(40, 0, qMax(100, viewW - 80), viewH);
        return;
    }
    m_container->resize(viewW, qMax(viewH, y + rowH + kSpacing));
}

QStringList GridWindow::selectedSerials() const
{
    QStringList out;
    for (const QString &serial : m_order) {
        DeviceTile *t = m_tiles.value(serial);
        if (t && t->isSelected()) {
            out << serial;
        }
    }
    return out;
}

void GridWindow::selectOnly(const QStringList &serials)
{
    for (auto *t : qAsConst(m_tiles)) {
        t->setSelected(serials.contains(t->serial()));
    }
    updateStatus();
}

void GridWindow::clearSelection()
{
    selectOnly(QStringList());
}

void GridWindow::setZoom(int tileWidth)
{
    m_tileWidth = qBound(kMinTileWidth, tileWidth, kMaxTileWidth);
    PandaSettings::instance().setUiTileWidth(m_tileWidth);
    relayout();
}

void GridWindow::zoomBy(int angleDelta)
{
    // 120 = one wheel notch; touchpad pinch sends smaller steps.
    setZoom(qRound(m_tileWidth * std::pow(1.08, angleDelta / 120.0)));
}

void GridWindow::beginBand(const QPoint &globalPos, const QString &pressedSerial)
{
    m_banding = true;
    m_bandOrigin = m_container->mapFromGlobal(globalPos);
    m_bandPressed = pressedSerial;
    m_bandBase.clear();
    for (const QString &s : selectedSerials()) {
        m_bandBase.insert(s);
    }
    m_band->hide();
}

void GridWindow::updateBand(const QPoint &globalPos)
{
    if (!m_banding) {
        return;
    }
    const QPoint p = m_container->mapFromGlobal(globalPos);
    if ((p - m_bandOrigin).manhattanLength() < 5 && m_band->isHidden()) {
        return; // still a click
    }
    const QRect r = QRect(m_bandOrigin, p).normalized();
    m_band->setGeometry(r);
    m_band->show();
    m_band->raise();
    // Live preview: what was selected plus every tile the box touches.
    for (auto *t : qAsConst(m_tiles)) {
        if (t->isHidden()) {
            continue;
        }
        t->setSelected(m_bandBase.contains(t->serial()) || t->geometry().intersects(r));
    }
}

void GridWindow::endBand(const QPoint &globalPos)
{
    if (!m_banding) {
        return;
    }
    updateBand(globalPos);
    if (m_band->isHidden() && !m_bandPressed.isEmpty()) {
        // Ctrl + click: toggle that phone.
        if (DeviceTile *t = m_tiles.value(m_bandPressed)) {
            t->setSelected(!t->isSelected());
        }
    }
    m_band->hide();
    m_banding = false;
    m_bandPressed.clear();
    updateStatus();
}

// ---- actions -------------------------------------------------------------------------------

QList<QPair<QString, QString>> GridWindow::phonesFor(const QStringList &serials) const
{
    QList<QPair<QString, QString>> phones;
    for (const QString &s : serials) {
        DeviceTile *t = m_tiles.value(s);
        phones.append({s, t ? t->displayName() : s});
    }
    return phones;
}

QStringList GridWindow::targetsFor(const QString &serial) const
{
    // A selected phone acts for the whole selection; an unselected one for itself.
    DeviceTile *t = m_tiles.value(serial);
    if (t && t->isSelected()) {
        return selectedSerials();
    }
    return serial.isEmpty() ? QStringList() : QStringList{serial};
}

void GridWindow::showContextMenu(const QString &serial, const QPoint &globalPos)
{
    DeviceTile *tile = m_tiles.value(serial);
    if (!tile) {
        return;
    }
    // Like Explorer: right-clicking an unselected phone selects just that phone.
    if (!tile->isSelected()) {
        selectOnly({serial});
    }
    const QStringList targets = selectedSerials();
    auto *menu = new ActionMenu(ActionMenu::Mode::Popup, this);
    if (targets.size() > 1) {
        menu->setTargets(tr("%1 telefon seçili").arg(targets.size()), tr("İşlemler seçili telefonların hepsine uygulanır"), false);
    } else {
        menu->setTargets(tile->numberText() + " · " + tile->displayName(), tr("Sadece bu telefon"), true);
    }
    connect(menu, &ActionMenu::actionTriggered, this, [this, targets](const QString &id) { runAction(id, targets); });
    connect(menu, &ActionMenu::textSubmitted, this, [this, targets](const QString &text) { sendText(text, targets); });
    menu->popupAt(globalPos);
}

void GridWindow::sendText(const QString &text, const QStringList &targets)
{
    const int n = InputSync::instance().sendTextTo(targets, text);
    statusBar()->showMessage(n > 0 ? tr("Metin %1 telefona gönderildi.").arg(n) : tr("Bağlı telefon yok."), 3000);
}

void GridWindow::runAction(const QString &id, const QStringList &targets)
{
    static const QStringList keys = {"back", "home", "appSwitch", "power", "volumeDown", "volumeUp"};
    if (targets.isEmpty()) {
        return;
    }
    if (keys.contains(id)) {
        if (InputSync::instance().runActionOn(targets, id) == 0) {
            statusBar()->showMessage(tr("Bağlı telefon yok."), 3000);
        }
        return;
    }
    auto forEachDevice = [&targets](const std::function<void(qsc::IDevice *)> &fn) {
        int n = 0;
        for (const QString &s : targets) {
            if (auto dev = qsc::IDeviceManage::getInstance().getDevice(s)) {
                fn(dev.data());
                ++n;
            }
        }
        return n;
    };

    if (id == "apk") {
        const QStringList files = QFileDialog::getOpenFileNames(this, tr("Kurulacak APK dosyaları"), QString(),
                                                                tr("Android paketleri (*.apk)"));
        runFiles(phonesFor(targets), files);
    } else if (id == "file") {
        const QStringList files = QFileDialog::getOpenFileNames(this, tr("Gönderilecek dosyalar"));
        runFiles(phonesFor(targets), files);
    } else if (id == "macro") {
        showPanel(Panel::Automation);
        statusBar()->showMessage(tr("Makroyu seçin, hedef \"Seçili telefonlar\" iken ▶ Oynat'a basın."), 6000);
    } else if (id == "big") {
        openBigView(targets.first());
    } else if (id == "screenshot") {
        const int n = forEachDevice([](qsc::IDevice *d) { d->screenshot(); });
        statusBar()->showMessage(tr("%1 ekran görüntüsü kaydediliyor: %2").arg(n).arg(QDir::toNativeSeparators(screenshotDir())), 6000);
    } else if (id == "screenOff" || id == "screenOn") {
        const bool on = id == "screenOn";
        forEachDevice([on](qsc::IDevice *d) { d->setDisplayPower(on); });
    } else if (id == "rename") {
        DeviceTile *t = m_tiles.value(targets.first());
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Yeniden adlandır"), tr("Yeni ad:"), QLineEdit::Normal,
                                                   t ? t->displayName() : QString(), &ok).trimmed();
        if (ok && !name.isEmpty() && t) {
            Config::getInstance().setNickName(t->serial(), name);
            t->setDisplayName(name);
        }
    } else if (id == "group") {
        QMenu menu(this);
        const auto groups = PandaSettings::instance().groups();
        for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
            menu.addAction(tr("%1 (%2)").arg(it.key()).arg(it.value().size()))->setData(it.key());
        }
        if (!groups.isEmpty()) {
            menu.addSeparator();
        }
        menu.addAction(tr("Yeni grup…"))->setData(QString());
        QAction *chosen = menu.exec(QCursor::pos());
        if (!chosen) {
            return;
        }
        QString name = chosen->data().toString();
        if (name.isEmpty()) {
            bool ok = false;
            name = QInputDialog::getText(this, tr("Yeni grup"), tr("Grup adı:"), QLineEdit::Normal, QString(), &ok).trimmed();
            if (!ok || name.isEmpty()) {
                return;
            }
        }
        QStringList serials = groups.value(name);
        for (const QString &s : targets) {
            if (!serials.contains(s)) {
                serials << s;
            }
        }
        PandaSettings::instance().setGroup(name, serials);
        m_autoPanel->refreshGroups();
        statusBar()->showMessage(tr("%1 telefon \"%2\" grubuna eklendi.").arg(targets.size()).arg(name), 4000);
    } else if (id == "wifi") {
        int n = 0;
        for (const QString &s : targets) {
            if (!s.contains(':') && !s.startsWith("demo-")) {
                switchToWireless(s);
                ++n;
            }
        }
        statusBar()->showMessage(n > 0 ? tr("%1 telefon kablosuza geçiriliyor…").arg(n)
                                       : tr("Seçilenlerde USB ile bağlı telefon yok."), 5000);
    } else if (id == "reboot") {
        if (QMessageBox::question(this, tr("Yeniden başlat"), tr("%1 telefon yeniden başlatılsın mı?").arg(targets.size()))
            != QMessageBox::Yes) {
            return;
        }
        for (const QString &s : targets) {
            auto *p = new qsc::AdbProcess(this);
            connect(p, &qsc::AdbProcess::adbProcessResult, p, [p](qsc::AdbProcess::ADB_EXEC_RESULT r) {
                if (r != qsc::AdbProcess::AER_SUCCESS_START) {
                    p->deleteLater();
                }
            });
            p->execute(s, {"reboot"});
        }
    } else if (id == "disconnect") {
        if (targets.size() > 1
            && QMessageBox::question(this, tr("Bağlantıyı kes"), tr("%1 telefonun bağlantısı kesilsin mi?").arg(targets.size()))
                   != QMessageBox::Yes) {
            return;
        }
        for (const QString &s : targets) {
            removeTile(s);
        }
        statusBar()->showMessage(tr("Bağlantı kesildi. Geri getirmek için \"Telefon bağla\"."), 5000);
    }
}

void GridWindow::openBigView(const QString &serial)
{
    DeviceTile *tile = m_tiles.value(serial);
    if (!tile || tile->state() != DeviceTile::State::Connected) {
        statusBar()->showMessage(tr("Büyük ekran için telefonun bağlı olması gerekiyor."), 4000);
        return;
    }
    const int sel = selectedSerials().size();
    m_bigView->open(tile, tile->isSelected() ? sel - 1 : 0);
    m_escShortcut->setEnabled(true);
    // Right click in the big view is Back / wake (handled by the tile itself);
    // the action list is docked next to it.
}

void GridWindow::navigateBigView(int dx, int dy)
{
    DeviceTile *cur = m_tiles.value(m_bigView->serial());
    if (!cur) {
        return;
    }
    const QPoint c = cur->geometry().center();
    DeviceTile *best = nullptr;
    int bestScore = INT_MAX;
    for (auto *t : qAsConst(m_tiles)) {
        if (t == cur || t->isHidden() || t->state() != DeviceTile::State::Connected) {
            continue;
        }
        const QPoint d = t->geometry().center() - c;
        const int along = dx != 0 ? d.x() * dx : d.y() * dy;   // must be positive: in that direction
        const int across = dx != 0 ? qAbs(d.y()) : qAbs(d.x()); // prefer the same row / column
        if (along <= 0) {
            continue;
        }
        const int score = along + 3 * across;
        if (score < bestScore) {
            bestScore = score;
            best = t;
        }
    }
    if (best) {
        openBigView(best->serial());
        m_scroll->ensureWidgetVisible(best);
    }
}

void GridWindow::runFiles(const QList<QPair<QString, QString>> &phones, const QStringList &files)
{
    if (files.isEmpty()) {
        return;
    }
    if (phones.isEmpty()) {
        statusBar()->showMessage(tr("Önce en az bir telefon seçin."), 5000);
        return;
    }
    showPanel(Panel::Apps);
    m_appPanel->installOrPush(phones, files);
    statusBar()->showMessage(tr("%1 dosya, %2 telefon için sıraya alındı.").arg(files.size()).arg(phones.size()), 4000);
}

// ---- events --------------------------------------------------------------------------------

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
    runFiles(phonesFor(selectedSerials()), files);
}

bool GridWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_chipOff && event->type() == QEvent::MouseButtonRelease) {
        for (QAbstractButton *b : m_filterGroup->buttons()) {
            if (b->property("filterKey").toString() == "problem") {
                b->click();
            }
        }
        return true;
    }
    if (m_scroll && watched == m_scroll->viewport()) {
        if (event->type() == QEvent::Resize) {
            relayout();
        } else if (event->type() == QEvent::Wheel) {
            auto *we = static_cast<QWheelEvent *>(event);
            if (we->modifiers() & Qt::ControlModifier) {
                zoomBy(we->angleDelta().y());
                return true;
            }
        }
    } else if (watched == m_container) {
        // Empty space between tiles: click clears the selection, Ctrl + drag draws a box.
        auto *me = static_cast<QMouseEvent *>(event);
        switch (event->type()) {
        case QEvent::MouseButtonPress:
            if (me->button() == Qt::LeftButton) {
                if (me->modifiers() & Qt::ControlModifier) {
                    beginBand(me->globalPos(), QString());
                } else {
                    clearSelection();
                }
                return true;
            }
            break;
        case QEvent::MouseMove:
            if (m_banding) {
                updateBand(me->globalPos());
                return true;
            }
            break;
        case QEvent::MouseButtonRelease:
            if (m_banding) {
                endBand(me->globalPos());
                return true;
            }
            break;
        default:
            break;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void GridWindow::restoreUiState()
{
    const PandaSettings &s = PandaSettings::instance();
    if (!restoreGeometry(s.uiGeometry())) {
        resize(1440, 900);
    }
    m_tileWidth = qBound(kMinTileWidth, s.uiTileWidth(), kMaxTileWidth);
    m_filter = s.uiFilter();
    for (QAbstractButton *b : m_filterGroup->buttons()) {
        b->setChecked(b->property("filterKey").toString() == m_filter);
    }
    const int g = m_groupFilter->findData(s.uiGroup());
    if (g > 0) {
        m_groupFilter->setCurrentIndex(g);
    }
    relayout();
}

void GridWindow::buildShortcuts()
{
    // Window-wide keys. A focused phone tile does not claim these, so they work
    // everywhere (Esc only while the big view is open).
    auto *find = new QShortcut(QKeySequence::Find, this);
    connect(find, &QShortcut::activated, this, [this]() {
        m_search->setFocus(Qt::ShortcutFocusReason);
        m_search->selectAll();
    });
    auto *refresh = new QShortcut(QKeySequence(Qt::Key_F5), this);
    connect(refresh, &QShortcut::activated, this, &GridWindow::connectAllPhones);
    m_escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    m_escShortcut->setEnabled(false);
    connect(m_escShortcut, &QShortcut::activated, m_bigView, &BigView::closeView);
    connect(m_bigView, &BigView::closed, this, [this]() { m_escShortcut->setEnabled(false); });
}

void GridWindow::closeEvent(QCloseEvent *event)
{
    PandaSettings::instance().setUiGeometry(saveGeometry());
    // The grid is the main window: closing it quits the application.
    event->accept();
    qApp->quit();
}
