// pandaX: synchronized control for the grid window.
// New file (not part of upstream QtScrcpy). Replaces GroupController for the
// grid: the tile that receives input is the "source"; when sync is on, the same
// input is sent to every other selected phone, scaled to that phone's frame
// size (the core maps positions proportionally: pos * frameSize / showSize).
#ifndef INPUTSYNC_H
#define INPUTSYNC_H

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <functional>

#include "../QtScrcpyCore/include/QtScrcpyCore.h"
#include "../macro/macro.h"

class DeviceTile;
class QMouseEvent;
class QWheelEvent;
class QKeyEvent;

class InputSync : public QObject
{
    Q_OBJECT
public:
    static InputSync &instance();

    void addTile(DeviceTile *tile);
    void removeTile(DeviceTile *tile);

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    // Direct input on a tile (positions are relative to `showSize`).
    void mouseEvent(DeviceTile *source, const QMouseEvent *event, const QSize &showSize);
    void wheelEvent(DeviceTile *source, const QWheelEvent *event, const QSize &showSize);
    void keyEvent(DeviceTile *source, const QKeyEvent *event, const QSize &showSize);
    // Named phone actions: back, home, appSwitch, power, volumeUp, volumeDown.
    static bool runAction(qsc::IDevice *device, const QString &name);
    // A one-shot action triggered on a tile (e.g. right click = Back).
    void tileAction(DeviceTile *source, const QString &name);
    // Toolbar actions: run on the selected phones, or on the last used phone
    // when nothing is selected. Returns how many phones received it.
    int actionToTargets(const QString &name);

    // Explicit targets (the right-click menu): returns how many phones got it.
    int runActionOn(const QStringList &serials, const QString &name);
    int sendTextTo(const QStringList &serials, const QString &text);

    // Sends text to the toolbar targets. ASCII goes through INJECT_TEXT;
    // other text (Turkish letters, emoji) through SET_CLIPBOARD + paste.
    int sendText(const QString &text);
    static void sendTextToDevices(const QList<qsc::IDevice *> &devices, const QString &text);

    // Macro recording: everything sent through InputSync is captured with
    // positions as fractions of the tile (plan 3.7).
    void startRecording();
    QList<MacroEvent> stopRecording();
    bool isRecording() const { return m_recording; }

signals:
    void enabledChanged(bool enabled);
    void recordingChanged(bool recording);
    void recordedCountChanged(int count);

private:
    explicit InputSync(QObject *parent = nullptr);

    struct Target {
        QPointer<qsc::IDevice> device;
        QSize frameSize;
    };
    QList<Target> mirrorTargets(DeviceTile *source) const;
    QList<Target> toolbarTargets() const;
    QList<qsc::IDevice *> devicesFor(const QStringList &serials) const;
    static Target targetFor(DeviceTile *tile);

    QList<QPointer<DeviceTile>> m_tiles;
    bool m_enabled = true; // sync is always on (user decision); there is no toggle in the UI
    QPointer<DeviceTile> m_lastSource;

    // Phones that received the current press; moves and the release go to the
    // same set even if the selection changes mid-drag (no stuck touches).
    QList<Target> m_pressTargets;
    bool m_pressActive = false;

    void append(MacroEvent e);
    void record(MacroEvent::Kind kind, const QString &text);
    void recordMouse(const QMouseEvent *event, const QSize &showSize);
    void recordWheel(const QWheelEvent *event, const QSize &showSize);
    void recordKey(const QKeyEvent *event);
    bool m_recording = false;
    QElapsedTimer m_recordClock;
    QList<MacroEvent> m_recorded;
};

#endif // INPUTSYNC_H
