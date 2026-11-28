// pandaX: single main window that shows every connected phone as a live tile.
// New file (not part of upstream QtScrcpy). Layout follows the approved
// mockup: left rail, one top bar, the grid, a side drawer, a status footer.
#ifndef GRIDWINDOW_H
#define GRIDWINDOW_H

#include <QDateTime>
#include <QElapsedTimer>
#include <QMainWindow>
#include <QMap>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTimer>

#include "adbprocess.h"
#include "../QtScrcpyCore/include/QtScrcpyCore.h"

class ActionMenu;
class AppManagerPanel;
class AutomationPanel;
class BigView;
class DeviceTile;
class QButtonGroup;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRubberBand;
class QScrollArea;
class QShortcut;
class QStackedWidget;
class QToolButton;
class SettingsPanel;

class GridWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit GridWindow(QWidget *settingsWindow, QWidget *parent = nullptr);
    ~GridWindow() override;

    // True while the grid window exists; the legacy Dialog then leaves device
    // windows to the grid instead of opening a VideoForm per phone.
    static bool isActive();

    void bringToFront();

public slots:
    // Runs `adb devices` and connects every phone that is not connected yet.
    void connectAllPhones();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    enum class Panel { None, Groups, Apps, Automation, Settings };

    // ui
    void buildUi();
    QWidget *buildRail();
    QWidget *buildTopBar();
    QWidget *buildSubBar();
    QWidget *buildDrawer();
    void buildFooter();
    void restoreUiState();
    void buildShortcuts();
    void showPanel(Panel panel);
    void updateStatus();
    void updateFooter();
    void refreshGroupFilter();

    // connecting
    void onDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size);
    void onDeviceDisconnected(const QString &serial);
    void onAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT result);
    void pollDevices();
    void pollDevicesNow();
    void runDeviceScan();
    void onAdbTimeout();
    bool shouldQueue(const QString &serial, const QStringList &adbSerials, bool manual) const;
    void noteFailure(const QString &serial);
    void reconnect(const QString &serial);
    void connectNextInQueue();
    void finishPending(const QString &serial);
    qsc::DeviceParams gridParams(const QString &serial);
    void switchToWireless(const QString &serial);

    // tiles, layout, selection
    DeviceTile *ensureTile(const QString &serial);
    void removeTile(const QString &serial);
    void relayout();
    bool tilePassesFilter(DeviceTile *tile) const;
    QStringList selectedSerials() const;
    void selectOnly(const QStringList &serials);
    void clearSelection();
    void setZoom(int tileWidth);
    void zoomBy(int angleDelta);
    void beginBand(const QPoint &globalPos, const QString &pressedSerial);
    void updateBand(const QPoint &globalPos);
    void endBand(const QPoint &globalPos);

    // actions (right-click menu, big view)
    void showContextMenu(const QString &serial, const QPoint &globalPos);
    QStringList targetsFor(const QString &serial) const;
    void runAction(const QString &id, const QStringList &targets);
    void sendText(const QString &text, const QStringList &targets);
    void openBigView(const QString &serial);
    void navigateBigView(int dx, int dy);
    void runFiles(const QList<QPair<QString, QString>> &phones, const QStringList &files);
    QList<QPair<QString, QString>> phonesFor(const QStringList &serials) const;

    QPointer<QWidget> m_settingsWindow;

    // ui parts
    QWidget *m_gridArea = nullptr; // holds the scroll area, big view sits on top
    QScrollArea *m_scroll = nullptr;
    QWidget *m_container = nullptr;
    QLabel *m_emptyHint = nullptr;
    QLabel *m_chipTotal = nullptr;
    QLabel *m_chipOn = nullptr;
    QLabel *m_chipOff = nullptr;
    QLabel *m_chipSel = nullptr;
    QButtonGroup *m_filterGroup = nullptr;
    QLineEdit *m_search = nullptr;
    QLabel *m_zoomLabel = nullptr;
    QComboBox *m_groupFilter = nullptr;
    QPushButton *m_selectAllBtn = nullptr;
    QWidget *m_drawer = nullptr;
    QLabel *m_drawerTitle = nullptr;
    QStackedWidget *m_drawerStack = nullptr;
    QMap<Panel, QToolButton *> m_railButtons;
    Panel m_panel = Panel::None;
    QLabel *m_adbLabel = nullptr;
    QLabel *m_autoLabel = nullptr;
    QLabel *m_resLabel = nullptr;
    QLabel *m_recLabel = nullptr;
    QRubberBand *m_band = nullptr;
    QShortcut *m_escShortcut = nullptr;
    BigView *m_bigView = nullptr;
    AppManagerPanel *m_appPanel = nullptr;
    AutomationPanel *m_autoPanel = nullptr;
    SettingsPanel *m_settingsPanel = nullptr;

    // tiles
    QMap<QString, DeviceTile *> m_tiles; // serial -> tile
    QStringList m_order;                 // tile order in the grid
    int m_tileWidth = 180;
    QString m_filter = "all";            // all / usb / wifi / problem

    // Ctrl + drag selection box (container coordinates)
    bool m_banding = false;
    QPoint m_bandOrigin;
    QString m_bandPressed;
    QSet<QString> m_bandBase;

    // Sequential connection queue: scrcpy's reverse tunnel listens on one
    // local port per connection attempt, so phones are started one at a time.
    qsc::AdbProcess m_adb;
    QStringList m_connectQueue;
    QString m_pendingSerial;
    QTimer m_pendingTimeout;
    quint16 m_nextPort = 27183;
    enum class AdbState { Unknown, Ok, Failed, NotResponding };
    AdbState m_adbState = AdbState::Unknown;
    QTimer m_adbWatchdog;
    QString m_lastAdbOut; // diagnostics: log a scan only when its answer changes

    // Diagnostics: window responsiveness and frame rate
    QTimer m_lagTimer;
    QElapsedTimer m_lagClock;
    QElapsedTimer m_lagWindow;
    qint64 m_lagMax = 0;
    quint64 m_lagFrames = 0;
    int m_lagLogs = 0;

    // Auto connect / reconnect (plan 3.5)
    QTimer m_pollTimer;
    bool m_manualScan = false;
    int m_lastUnauthorized = 0;
    QSet<QString> m_userRemoved;            // disconnected by the user: no auto reconnect
    QMap<QString, int> m_failCount;         // consecutive failed attempts
    QMap<QString, QDateTime> m_retryAt;     // back-off before the next attempt
    QMap<QString, QString> m_usbToWireless; // usb serial -> "ip:5555"
    QSet<QString> m_selectOnConnect;        // keep selection across the Wi-Fi switch
    QSet<QString> m_forceConnect;           // connect even if auto connect is off

    // footer resource meter
    QTimer m_resTimer;
    QElapsedTimer m_resClock;
    qint64 m_lastCpu100ns = 0;
};

#endif // GRIDWINDOW_H
