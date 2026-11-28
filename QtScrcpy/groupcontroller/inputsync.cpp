// pandaX: synchronized control for the grid window. See inputsync.h.
#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QWheelEvent>

#include "inputsync.h"
#include "../ui/devicetile.h"

InputSync &InputSync::instance()
{
    static InputSync sync;
    return sync;
}

InputSync::InputSync(QObject *parent) : QObject(parent) {}

void InputSync::addTile(DeviceTile *tile)
{
    if (tile && !m_tiles.contains(tile)) {
        m_tiles.append(tile);
    }
}

void InputSync::removeTile(DeviceTile *tile)
{
    m_tiles.removeAll(tile);
    m_tiles.removeAll(nullptr);
}

void InputSync::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    emit enabledChanged(enabled);
}

InputSync::Target InputSync::targetFor(DeviceTile *tile)
{
    Target t;
    if (tile && tile->isConnected() && tile->frameSize().isValid()) {
        t.device = qsc::IDeviceManage::getInstance().getDevice(tile->serial());
        t.frameSize = tile->frameSize();
    }
    return t;
}

QList<InputSync::Target> InputSync::mirrorTargets(DeviceTile *source) const
{
    // The source always comes first so it reacts with no extra delay.
    QList<Target> targets;
    Target self = targetFor(source);
    if (self.device) {
        targets.append(self);
    }
    // Sync is always on, but only for the selection: input on a selected phone
    // goes to every selected phone; input on an unselected phone stays there.
    if (!m_enabled || !source || !source->isSelected()) {
        return targets;
    }
    QSet<QString> seen{source->serial()}; // a big-view tile and its grid twin are one phone
    for (const auto &tile : m_tiles) {
        if (!tile || tile == source || !tile->isSelected() || seen.contains(tile->serial())) {
            continue;
        }
        Target t = targetFor(tile);
        if (t.device) {
            seen.insert(tile->serial());
            targets.append(t);
        }
    }
    return targets;
}

QList<qsc::IDevice *> InputSync::devicesFor(const QStringList &serials) const
{
    QList<qsc::IDevice *> out;
    for (const QString &s : serials) {
        auto dev = qsc::IDeviceManage::getInstance().getDevice(s);
        if (dev) {
            out << dev.data();
        }
    }
    return out;
}

int InputSync::runActionOn(const QStringList &serials, const QString &name)
{
    const QList<qsc::IDevice *> devices = devicesFor(serials);
    if (!devices.isEmpty()) {
        record(MacroEvent::Kind::Action, name);
    }
    for (qsc::IDevice *d : devices) {
        runAction(d, name);
    }
    return devices.size();
}

int InputSync::sendTextTo(const QStringList &serials, const QString &text)
{
    const QList<qsc::IDevice *> devices = devicesFor(serials);
    if (text.isEmpty() || devices.isEmpty()) {
        return 0;
    }
    record(MacroEvent::Kind::Text, text);
    sendTextToDevices(devices, text);
    return devices.size();
}

QList<InputSync::Target> InputSync::toolbarTargets() const
{
    QList<Target> targets;
    for (const auto &tile : m_tiles) {
        if (tile && tile->isSelected()) {
            Target t = targetFor(tile);
            if (t.device) {
                targets.append(t);
            }
        }
    }
    if (targets.isEmpty() && m_lastSource) {
        Target t = targetFor(m_lastSource);
        if (t.device) {
            targets.append(t);
        }
    }
    return targets;
}

void InputSync::mouseEvent(DeviceTile *source, const QMouseEvent *event, const QSize &showSize)
{
    m_lastSource = source;
    QList<Target> targets;
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
        m_pressTargets = mirrorTargets(source);
        m_pressActive = true;
        targets = m_pressTargets;
        break;
    case QEvent::MouseMove:
        targets = m_pressActive ? m_pressTargets : mirrorTargets(source);
        break;
    case QEvent::MouseButtonRelease:
        targets = m_pressActive ? m_pressTargets : mirrorTargets(source);
        if (event->buttons() == Qt::NoButton) {
            m_pressActive = false;
            m_pressTargets.clear();
        }
        break;
    default:
        return;
    }
    if (!targets.isEmpty()) {
        recordMouse(event, showSize);
    }
    for (const Target &t : qAsConst(targets)) {
        if (t.device) {
            t.device->mouseEvent(event, t.frameSize, showSize);
        }
    }
}

void InputSync::wheelEvent(DeviceTile *source, const QWheelEvent *event, const QSize &showSize)
{
    m_lastSource = source;
    recordWheel(event, showSize);
    const QList<Target> targets = mirrorTargets(source);
    for (const Target &t : targets) {
        if (t.device) {
            t.device->wheelEvent(event, t.frameSize, showSize);
        }
    }
}

void InputSync::keyEvent(DeviceTile *source, const QKeyEvent *event, const QSize &showSize)
{
    m_lastSource = source;
    recordKey(event);
    const QList<Target> targets = mirrorTargets(source);
    for (const Target &t : targets) {
        if (t.device) {
            t.device->keyEvent(event, t.frameSize, showSize);
        }
    }
}

// ---- named actions (also used by macro playback) ----------------------------

bool InputSync::runAction(qsc::IDevice *d, const QString &name)
{
    if (!d) {
        return false;
    }
    if (name == "back") {
        // Like Panda: Back also wakes the phone when its screen is off
        // (scrcpy's BACK_OR_SCREEN_ON: a key press and release).
        d->postBackOrScreenOn(true);
        d->postBackOrScreenOn(false);
    } else if (name == "home") {
        d->postGoHome();
    } else if (name == "appSwitch") {
        d->postAppSwitch();
    } else if (name == "power") {
        d->postPower();
    } else if (name == "volumeUp") {
        d->postVolumeUp();
    } else if (name == "volumeDown") {
        d->postVolumeDown();
    } else {
        return false;
    }
    return true;
}

void InputSync::tileAction(DeviceTile *source, const QString &name)
{
    m_lastSource = source;
    record(MacroEvent::Kind::Action, name);
    const QList<Target> targets = mirrorTargets(source);
    for (const Target &t : targets) {
        runAction(t.device.data(), name);
    }
}

int InputSync::actionToTargets(const QString &name)
{
    const QList<Target> targets = toolbarTargets();
    if (!targets.isEmpty()) {
        record(MacroEvent::Kind::Action, name);
    }
    for (const Target &t : targets) {
        runAction(t.device.data(), name);
    }
    return targets.size();
}

void InputSync::sendTextToDevices(const QList<qsc::IDevice *> &devices, const QString &text)
{
    if (text.isEmpty() || devices.isEmpty()) {
        return;
    }
    bool ascii = true;
    for (const QChar &c : text) {
        if (c.unicode() > 0x7E || (c.unicode() < 0x20 && c != '\n' && c != '\t')) {
            ascii = false;
            break;
        }
    }
    if (ascii) {
        for (qsc::IDevice *d : devices) {
            QString copy = text;
            d->postTextInput(copy);
        }
        return;
    }
    // The core sends SET_CLIPBOARD with the PC clipboard's text, so put our
    // text there for the duration of the call and restore the user's clipboard.
    QClipboard *board = QApplication::clipboard();
    QMimeData *saved = new QMimeData;
    if (const QMimeData *cur = board->mimeData()) {
        for (const QString &fmt : cur->formats()) {
            saved->setData(fmt, cur->data(fmt));
        }
    }
    board->setText(text);
    for (qsc::IDevice *d : devices) {
        d->setDeviceClipboard(true);
    }
    board->setMimeData(saved); // takes ownership
}

int InputSync::sendText(const QString &text)
{
    if (text.isEmpty()) {
        return 0;
    }
    QList<qsc::IDevice *> devices;
    for (const Target &t : toolbarTargets()) {
        if (t.device) {
            devices << t.device.data();
        }
    }
    if (!devices.isEmpty()) {
        record(MacroEvent::Kind::Text, text);
    }
    sendTextToDevices(devices, text);
    return devices.size();
}

// ---- macro recording ------------------------------------------------------------

void InputSync::startRecording()
{
    m_recording = true;
    m_recorded.clear();
    m_recordClock.start();
    emit recordingChanged(true);
}

QList<MacroEvent> InputSync::stopRecording()
{
    m_recording = false;
    emit recordingChanged(false);
    QList<MacroEvent> out;
    out.swap(m_recorded);
    return out;
}

void InputSync::append(MacroEvent e)
{
    e.t = m_recordClock.elapsed();
    m_recorded.append(e);
    emit recordedCountChanged(m_recorded.size());
}

void InputSync::record(MacroEvent::Kind kind, const QString &text)
{
    if (!m_recording) {
        return;
    }
    MacroEvent e;
    e.kind = kind;
    e.text = text;
    append(e);
}

void InputSync::recordMouse(const QMouseEvent *event, const QSize &showSize)
{
    if (!m_recording || showSize.isEmpty()) {
        return;
    }
    MacroEvent e;
    e.kind = MacroEvent::Kind::Mouse;
    e.qtType = event->type();
    e.x = qBound(0.0, event->localPos().x() / showSize.width(), 1.0);
    e.y = qBound(0.0, event->localPos().y() / showSize.height(), 1.0);
    e.button = event->button();
    e.buttons = static_cast<int>(event->buttons());
    e.modifiers = static_cast<int>(event->modifiers());
    append(e);
}

void InputSync::recordWheel(const QWheelEvent *event, const QSize &showSize)
{
    if (!m_recording || showSize.isEmpty()) {
        return;
    }
    MacroEvent e;
    e.kind = MacroEvent::Kind::Wheel;
    e.x = qBound(0.0, event->position().x() / showSize.width(), 1.0);
    e.y = qBound(0.0, event->position().y() / showSize.height(), 1.0);
    e.angleDelta = event->angleDelta();
    e.modifiers = static_cast<int>(event->modifiers());
    append(e);
}

void InputSync::recordKey(const QKeyEvent *event)
{
    if (!m_recording) {
        return;
    }
    MacroEvent e;
    e.kind = MacroEvent::Kind::Key;
    e.qtType = event->type();
    e.key = event->key();
    e.modifiers = static_cast<int>(event->modifiers());
    e.text = event->text();
    e.autoRepeat = event->isAutoRepeat();
    append(e);
}
