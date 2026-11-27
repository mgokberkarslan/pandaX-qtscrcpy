// pandaX: single main window that shows every connected phone as a live tile.
// New file (not part of upstream QtScrcpy).
#ifndef GRIDWINDOW_H
#define GRIDWINDOW_H

#include <QMainWindow>
#include <QMap>
#include <QPointer>
#include <QStringList>
#include <QTimer>

#include "adbprocess.h"
#include "../QtScrcpyCore/include/QtScrcpyCore.h"

class DeviceTile;
class QScrollArea;
class QLabel;
class QSlider;
class QAction;
class QDockWidget;
class QLineEdit;
class AppManagerPanel;
class QWidget;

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
    void buildUi();
    void onDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size);
    void onDeviceDisconnected(const QString &serial);
    void onAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT result);
    void connectNextInQueue();
    void finishPending(const QString &serial);
    qsc::DeviceParams gridParams(const QString &serial);

    DeviceTile *ensureTile(const QString &serial);
    void removeTile(const QString &serial);
    void relayout();
    void enterFocus(const QString &serial);
    void leaveFocus();
    void updateStatus();
    void updateSyncButton();
    void reportSent(int count);
    void runFiles(const QList<QPair<QString, QString>> &phones, const QStringList &files);

    QPointer<QWidget> m_settingsWindow;
    AppManagerPanel *m_appPanel = nullptr;
    QDockWidget *m_appDock = nullptr;
    QAction *m_appsAction = nullptr;
    QAction *m_syncAction = nullptr;
    QLineEdit *m_textEdit = nullptr;

    QScrollArea *m_scroll = nullptr;
    QWidget *m_container = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_emptyHint = nullptr;
    QSlider *m_sizeSlider = nullptr;
    QAction *m_backAction = nullptr;

    QMap<QString, DeviceTile *> m_tiles; // serial -> tile
    QStringList m_order;                 // tile order in the grid
    QString m_focusSerial;               // non-empty while in focus view

    // Sequential connection queue: scrcpy's reverse tunnel listens on one
    // local port per connection attempt, so phones are started one at a time.
    qsc::AdbProcess m_adb;
    QStringList m_connectQueue;
    QString m_pendingSerial;
    QTimer m_pendingTimeout;
    quint16 m_nextPort = 27183;
};

#endif // GRIDWINDOW_H
