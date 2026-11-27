// pandaX: synchronized control for the grid window.
// New file (not part of upstream QtScrcpy). Replaces GroupController for the
// grid: the tile that receives input is the "source"; when sync is on, the same
// input is sent to every other selected phone, scaled to that phone's frame
// size (the core maps positions proportionally: pos * frameSize / showSize).
#ifndef INPUTSYNC_H
#define INPUTSYNC_H

#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <functional>

#include "../QtScrcpyCore/include/QtScrcpyCore.h"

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
    // A one-shot action triggered on a tile (e.g. right click = Back).
    void tileAction(DeviceTile *source, const std::function<void(qsc::IDevice *)> &action);

    // Toolbar actions: run on the selected phones, or on the last used phone
    // when nothing is selected. Returns how many phones received it.
    int toTargets(const std::function<void(qsc::IDevice *)> &action);

    // Sends text to the toolbar targets. ASCII goes through INJECT_TEXT;
    // other text (Turkish letters, emoji) through SET_CLIPBOARD + paste.
    int sendText(const QString &text);

signals:
    void enabledChanged(bool enabled);

private:
    explicit InputSync(QObject *parent = nullptr);

    struct Target {
        QPointer<qsc::IDevice> device;
        QSize frameSize;
    };
    QList<Target> mirrorTargets(DeviceTile *source) const;
    QList<Target> toolbarTargets() const;
    static Target targetFor(DeviceTile *tile);

    QList<QPointer<DeviceTile>> m_tiles;
    bool m_enabled = false;
    QPointer<DeviceTile> m_lastSource;

    // Phones that received the current press; moves and the release go to the
    // same set even if the selection changes mid-drag (no stuck touches).
    QList<Target> m_pressTargets;
    bool m_pressActive = false;
};

#endif // INPUTSYNC_H
