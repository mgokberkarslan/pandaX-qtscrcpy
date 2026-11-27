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
    if (!m_enabled) {
        return targets;
    }
    for (const auto &tile : m_tiles) {
        if (!tile || tile == source || !tile->isSelected()) {
            continue;
        }
        Target t = targetFor(tile);
        if (t.device) {
            targets.append(t);
        }
    }
    return targets;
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
    for (const Target &t : qAsConst(targets)) {
        if (t.device) {
            t.device->mouseEvent(event, t.frameSize, showSize);
        }
    }
}

void InputSync::wheelEvent(DeviceTile *source, const QWheelEvent *event, const QSize &showSize)
{
    m_lastSource = source;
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
    const QList<Target> targets = mirrorTargets(source);
    for (const Target &t : targets) {
        if (t.device) {
            t.device->keyEvent(event, t.frameSize, showSize);
        }
    }
}

void InputSync::tileAction(DeviceTile *source, const std::function<void(qsc::IDevice *)> &action)
{
    m_lastSource = source;
    const QList<Target> targets = mirrorTargets(source);
    for (const Target &t : targets) {
        if (t.device) {
            action(t.device.data());
        }
    }
}

int InputSync::toTargets(const std::function<void(qsc::IDevice *)> &action)
{
    const QList<Target> targets = toolbarTargets();
    for (const Target &t : targets) {
        if (t.device) {
            action(t.device.data());
        }
    }
    return targets.size();
}

int InputSync::sendText(const QString &text)
{
    if (text.isEmpty()) {
        return 0;
    }
    bool ascii = true;
    for (const QChar &c : text) {
        if (c.unicode() > 0x7E || (c.unicode() < 0x20 && c != '\n' && c != '\t')) {
            ascii = false;
            break;
        }
    }

    if (ascii) {
        return toTargets([&text](qsc::IDevice *d) {
            QString copy = text;
            d->postTextInput(copy);
        });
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
    const int count = toTargets([](qsc::IDevice *d) { d->setDeviceClipboard(true); });
    board->setMimeData(saved); // takes ownership
    return count;
}
