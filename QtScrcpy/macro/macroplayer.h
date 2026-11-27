// pandaX: plays a Macro with its original timing (scaled by a speed factor)
// and a repeat count. Events go to a sink function, so the player has no
// device dependency (unit tested). Stopping releases a held touch / key.
// New file (not part of upstream QtScrcpy).
#ifndef PANDAX_MACROPLAYER_H
#define PANDAX_MACROPLAYER_H

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <functional>

#include "macro.h"

class MacroPlayer : public QObject
{
    Q_OBJECT
public:
    using Sink = std::function<void(const MacroEvent &)>;

    explicit MacroPlayer(QObject *parent = nullptr);

    // Pause between two repetitions.
    static constexpr int kRepeatGapMs = 300;

    bool play(const Macro &macro, int repeat, double speed, Sink sink);
    void stop();
    bool isPlaying() const { return m_playing; }
    const QString &macroName() const { return m_macro.name; }

signals:
    void progress(int round, int rounds); // round is 1-based
    void finished(bool completed);

private:
    void scheduleNext();
    void fireDue();
    void releaseHeld();

    Macro m_macro;
    Sink m_sink;
    int m_repeat = 1;
    int m_round = 0;
    double m_speed = 1.0;
    int m_index = 0;
    bool m_playing = false;
    QElapsedTimer m_clock; // since the start of the current round
    QTimer m_timer;

    // Held state, so stop() can release it.
    bool m_mouseDown = false;
    MacroEvent m_lastMouse;
    QList<MacroEvent> m_keysDown;
};

#endif // PANDAX_MACROPLAYER_H
