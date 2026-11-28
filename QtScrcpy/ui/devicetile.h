// pandaX: grid tile showing one phone's live screen inside GridWindow.
// New file (not part of upstream QtScrcpy). Reuses QYUVOpenGLWidget and the
// same event forwarding as VideoForm, without any top-level window logic.
//
// Mouse rules (approved mockup): plain click/drag/wheel/keys go to the phone
// (mirrored to the selection by InputSync); Ctrl+click and Ctrl+drag select;
// Ctrl+wheel zooms the grid; right click opens the action menu.
#ifndef DEVICETILE_H
#define DEVICETILE_H

#include <QFrame>
#include <QImage>
#include <QPointer>

#include "../QtScrcpyCore/include/QtScrcpyCore.h"

class QYUVOpenGLWidget;
class QLabel;
class QPushButton;
class QWidget;

class DeviceTile : public QFrame, public qsc::DeviceObserver
{
    Q_OBJECT
public:
    enum class State { Connecting, Connected, Disconnected };

    explicit DeviceTile(const QString &serial, QWidget *parent = nullptr);
    ~DeviceTile() override;

    const QString &serial() const { return m_serial; }
    const QSize &frameSize() const { return m_frameSize; }

    void setDisplayName(const QString &name);
    QString displayName() const;
    void setNumber(int number);
    QString numberText() const;
    QString connectionType() const; // "USB" or "Wi-Fi"

    void setState(State state);
    State state() const { return m_state; }
    // Kept for callers of the stage 2-7 API.
    void setConnected(bool connected) { setState(connected ? State::Connecting : State::Disconnected); }
    bool isConnected() const { return m_state != State::Disconnected; }

    bool isSelected() const;
    void setSelected(bool selected);

    // Big-screen copy of a grid tile: selection follows `twin`, no name row,
    // Ctrl + arrow keys ask for the neighbouring phone.
    void makeBigViewOf(DeviceTile *twin);
    bool isBigView() const { return !m_twin.isNull(); }

    // Last picture on screen (used to fill the big view until a new frame comes).
    QImage snapshot() const;

    // Resize the tile so the video area is `videoWidth` wide (grid mode).
    void setVideoWidth(int videoWidth);
    // Resize the tile so it fits inside `area` (big view).
    void fitInto(const QSize &area);

    // Diagnostics: frames received by all tiles since start.
    static quint64 framesReceived() { return s_framesReceived; }

signals:
    void selectionChanged(const QString &serial, bool selected);
    void frameSizeChanged(const QString &serial);
    void filesDropped(const QString &serial, const QStringList &files);
    void bigViewRequested(const QString &serial);
    void contextMenuRequested(const QString &serial, const QPoint &globalPos);
    void reconnectRequested(const QString &serial);
    // Ctrl + left button: press / drag / release, in global coordinates.
    void ctrlPressed(const QString &serial, const QPoint &globalPos);
    void ctrlDragged(const QPoint &globalPos);
    void ctrlReleased(const QPoint &globalPos);
    void zoomRequested(int angleDelta);
    void navigateRequested(int dx, int dy); // big view: Ctrl + arrows

protected:
    // qsc::DeviceObserver
    void onFrame(int width, int height, uint8_t *dataY, uint8_t *dataU, uint8_t *dataV,
                 int linesizeY, int linesizeU, int linesizeV) override;
    void onVideoSessionChanged(const QSize &size, bool clientResized) override;

    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    bool focusNextPrevChild(bool next) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    QPointer<qsc::IDevice> device() const;
    void setFrameSizeInternal(const QSize &size);
    float ratio() const;
    void applyVideoSize(const QSize &videoSize);
    void updateStyle();
    void updateOverlay();
    // Shared handling for presses on the video and on the tile frame.
    bool handleSelectionMouse(QMouseEvent *event);
    void handleMouse(QMouseEvent *event);
    void handleWheel(QWheelEvent *event);
    void logRendererOnce();
    static quint64 s_framesReceived;

    QString m_serial;
    QSize m_frameSize;
    State m_state = State::Connecting;
    bool m_selected = false;
    bool m_gotFrame = false;
    bool m_ctrlDrag = false;
    int m_number = 0;
    int m_videoWidth = 180;
    QPointer<DeviceTile> m_twin;

    QWidget *m_header = nullptr;
    QLabel *m_num = nullptr;
    QLabel *m_name = nullptr;
    QLabel *m_dot = nullptr;
    QLabel *m_conn = nullptr;
    QFrame *m_ring = nullptr;   // selection glow
    QFrame *m_screen = nullptr; // rounded border around the video
    QYUVOpenGLWidget *m_video = nullptr;
    QWidget *m_overlay = nullptr;
    QLabel *m_overlayIcon = nullptr;
    QLabel *m_overlayText = nullptr;
    QLabel *m_overlaySub = nullptr;
    QPushButton *m_reconnect = nullptr;
    QLabel *m_snapshot = nullptr;
};

#endif // DEVICETILE_H
