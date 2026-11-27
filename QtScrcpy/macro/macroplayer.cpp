// pandaX: macro playback. See macroplayer.h.
#include <QEvent>

#include "macroplayer.h"

MacroPlayer::MacroPlayer(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &MacroPlayer::fireDue);
}

bool MacroPlayer::play(const Macro &macro, int repeat, double speed, Sink sink)
{
    if (m_playing || macro.events.isEmpty() || !sink) {
        return false;
    }
    m_macro = macro;
    m_sink = std::move(sink);
    m_repeat = qMax(1, repeat);
    m_speed = qBound(0.1, speed, 10.0);
    m_round = 1;
    m_index = 0;
    m_playing = true;
    m_mouseDown = false;
    m_keysDown.clear();
    m_clock.start();
    emit progress(m_round, m_repeat);
    scheduleNext();
    return true;
}

void MacroPlayer::stop()
{
    if (!m_playing) {
        return;
    }
    m_timer.stop();
    releaseHeld();
    m_playing = false;
    emit finished(false);
}

void MacroPlayer::scheduleNext()
{
    const qint64 due = static_cast<qint64>(m_macro.events[m_index].t / m_speed);
    m_timer.start(static_cast<int>(qMax<qint64>(0, due - m_clock.elapsed())));
}

void MacroPlayer::fireDue()
{
    if (!m_playing) {
        return;
    }
    // Send every event that is due (several can share a millisecond).
    while (m_index < m_macro.events.size()) {
        const MacroEvent &e = m_macro.events[m_index];
        if (static_cast<qint64>(e.t / m_speed) > m_clock.elapsed()) {
            break;
        }
        if (e.kind == MacroEvent::Kind::Mouse) {
            m_lastMouse = e;
            if (e.qtType == QEvent::MouseButtonPress || e.qtType == QEvent::MouseButtonDblClick) {
                m_mouseDown = true;
            } else if (e.qtType == QEvent::MouseButtonRelease && e.buttons == 0) {
                m_mouseDown = false;
            }
        } else if (e.kind == MacroEvent::Kind::Key) {
            if (e.qtType == QEvent::KeyPress && !e.autoRepeat) {
                m_keysDown.append(e);
            } else if (e.qtType == QEvent::KeyRelease) {
                for (int i = m_keysDown.size() - 1; i >= 0; --i) {
                    if (m_keysDown[i].key == e.key) {
                        m_keysDown.removeAt(i);
                    }
                }
            }
        }
        m_sink(e);
        ++m_index;
        if (!m_playing) {
            return; // the sink stopped us
        }
    }

    if (m_index < m_macro.events.size()) {
        scheduleNext();
        return;
    }
    if (m_round < m_repeat) {
        ++m_round;
        m_index = 0;
        emit progress(m_round, m_repeat);
        QTimer::singleShot(kRepeatGapMs, this, [this]() {
            if (m_playing) {
                m_clock.restart();
                scheduleNext();
            }
        });
        return;
    }
    releaseHeld(); // a macro recorded mid-drag must not leave a finger down
    m_playing = false;
    emit finished(true);
}

void MacroPlayer::releaseHeld()
{
    if (m_mouseDown && m_sink) {
        MacroEvent up = m_lastMouse;
        up.qtType = QEvent::MouseButtonRelease;
        up.button = Qt::LeftButton;
        up.buttons = 0;
        m_sink(up);
        m_mouseDown = false;
    }
    for (const MacroEvent &k : qAsConst(m_keysDown)) {
        MacroEvent up = k;
        up.qtType = QEvent::KeyRelease;
        up.autoRepeat = false;
        if (m_sink) {
            m_sink(up);
        }
    }
    m_keysDown.clear();
}
