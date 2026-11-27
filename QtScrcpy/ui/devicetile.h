// pandaX: grid tile showing one phone's live screen inside GridWindow.
// New file (not part of upstream QtScrcpy). Reuses QYUVOpenGLWidget and the
// same event forwarding as VideoForm, without any top-level window logic.
#ifndef DEVICETILE_H
#define DEVICETILE_H

#include <QFrame>
#include <QPointer>

#include "../QtScrcpyCore/include/QtScrcpyCore.h"

class QYUVOpenGLWidget;
class QLabel;
class QCheckBox;
class QToolButton;

class DeviceTile : public QFrame, public qsc::DeviceObserver
{
    Q_OBJECT
public:
    explicit DeviceTile(const QString &serial, QWidget *parent = nullptr);
    ~DeviceTile() override;

    const QString &serial() const { return m_serial; }
    const QSize &frameSize() const { return m_frameSize; }

    void setDisplayName(const QString &name);
    QString displayName() const;
    void setConnected(bool connected);
    bool isConnected() const { return m_connected; }

    bool isSelected() const;
    void setSelected(bool selected);

    // Resize the tile so the video area is `videoWidth` wide (grid mode).
    void setVideoWidth(int videoWidth);
    // Resize the tile so it fits inside `area` (focus mode).
    void fitInto(const QSize &area);

signals:
    void selectionChanged(const QString &serial, bool selected);
    void focusRequested(const QString &serial);
    void closeRequested(const QString &serial);
    void frameSizeChanged(const QString &serial);
    void filesDropped(const QString &serial, const QStringList &files);

protected:
    // qsc::DeviceObserver
    void onFrame(int width, int height, uint8_t *dataY, uint8_t *dataU, uint8_t *dataV,
                 int linesizeY, int linesizeU, int linesizeV) override;
    void updateFPS(quint32 fps) override;
    void onVideoSessionChanged(const QSize &size, bool clientResized) override;

    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    bool focusNextPrevChild(bool next) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    QPointer<qsc::IDevice> device() const;
    void setFrameSizeInternal(const QSize &size);
    float ratio() const;
    void applyVideoSize(const QSize &videoSize);
    void updateStyle();
    void handleMouse(QMouseEvent *event);
    void handleWheel(QWheelEvent *event);

    QString m_serial;
    QSize m_frameSize;
    bool m_connected = true;
    int m_videoWidth = 240;

    QWidget *m_videoHolder = nullptr;
    QYUVOpenGLWidget *m_video = nullptr;
    QLabel *m_overlay = nullptr;
    QCheckBox *m_select = nullptr;
    QLabel *m_name = nullptr;
    QLabel *m_status = nullptr;
    QToolButton *m_closeBtn = nullptr;
};

#endif // DEVICETILE_H
