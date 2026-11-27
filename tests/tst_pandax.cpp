// pandaX unit tests: macros (JSON, playback), schedules, settings storage.
#include <QElapsedTimer>
#include <QEvent>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "macro.h"
#include "macroplayer.h"
#include "pandasettings.h"
#include "schedule.h"

namespace {
MacroEvent mouse(qint64 t, int type, double x, double y, int buttons)
{
    MacroEvent e;
    e.t = t;
    e.kind = MacroEvent::Kind::Mouse;
    e.qtType = type;
    e.x = x;
    e.y = y;
    e.button = (type == QEvent::MouseMove) ? 0 : Qt::LeftButton;
    e.buttons = buttons;
    return e;
}
} // namespace

class TestPandaX : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir m_data;

private slots:
    void initTestCase()
    {
        QVERIFY(m_data.isValid());
        qputenv("PANDAX_DATA_DIR", m_data.path().toLocal8Bit());
    }

    // ---- Macro storage ----
    void macroJsonRoundTrip()
    {
        Macro m;
        m.name = QString::fromUtf8("Giriş: test/1");
        m.events << mouse(0, QEvent::MouseButtonPress, 0.25, 0.75, Qt::LeftButton);
        MacroEvent wheel;
        wheel.t = 10;
        wheel.kind = MacroEvent::Kind::Wheel;
        wheel.x = 0.5;
        wheel.y = 0.5;
        wheel.angleDelta = QPoint(0, -120);
        m.events << wheel;
        MacroEvent key;
        key.t = 20;
        key.kind = MacroEvent::Kind::Key;
        key.qtType = QEvent::KeyPress;
        key.key = Qt::Key_A;
        key.text = "a";
        key.modifiers = Qt::ShiftModifier;
        m.events << key;
        MacroEvent action;
        action.t = 30;
        action.kind = MacroEvent::Kind::Action;
        action.text = "home";
        m.events << action;
        MacroEvent text;
        text.t = 40;
        text.kind = MacroEvent::Kind::Text;
        text.text = QString::fromUtf8("çğıöşü 😀");
        m.events << text;

        Macro back;
        QString err;
        QVERIFY2(Macro::fromJson(m.toJson(), &back, &err), qPrintable(err));
        QCOMPARE(back.name, m.name);
        QCOMPARE(back.events.size(), m.events.size());
        for (int i = 0; i < m.events.size(); ++i) {
            QVERIFY2(back.events[i] == m.events[i], qPrintable(QString("event %1 differs").arg(i)));
        }
        QCOMPARE(back.durationMs(), qint64(40));

        // File storage; the name contains '/' and ':' which are not allowed in file names.
        QTemporaryDir dir;
        QVERIFY(m.save(dir.path(), &err));
        QVERIFY(!Macro::fileNameFor(m.name).contains('/'));
        QCOMPARE(Macro::listNames(dir.path()), QStringList{m.name});
        Macro loaded;
        QVERIFY(Macro::load(QDir(dir.path()).filePath(Macro::fileNameFor(m.name)), &loaded, &err));
        QCOMPARE(loaded.events.size(), 5);
        QVERIFY(Macro::remove(dir.path(), m.name));
        QVERIFY(Macro::listNames(dir.path()).isEmpty());

        QVERIFY(!Macro::fromJson("{\"format\":\"other\"}", &back, &err));
        QVERIFY(!Macro::fromJson("not json", &back, &err));
    }

    // ---- Playback ----
    void playerOrderTimingRepeat()
    {
        Macro m;
        m.name = "t";
        m.events << mouse(0, QEvent::MouseButtonPress, 0.1, 0.1, Qt::LeftButton)
                 << mouse(60, QEvent::MouseMove, 0.2, 0.2, Qt::LeftButton)
                 << mouse(120, QEvent::MouseButtonRelease, 0.3, 0.3, 0);

        MacroPlayer player;
        QList<MacroEvent> got;
        QList<qint64> at;
        QElapsedTimer clock;
        clock.start();
        QSignalSpy done(&player, &MacroPlayer::finished);
        QSignalSpy progress(&player, &MacroPlayer::progress);
        QVERIFY(player.play(m, 2, 1.0, [&](const MacroEvent &e) {
            got << e;
            at << clock.elapsed();
        }));
        QVERIFY(!player.play(m, 1, 1.0, [](const MacroEvent &) {})); // already playing
        QVERIFY(done.wait(3000));
        QCOMPARE(done.first().first().toBool(), true);
        QCOMPARE(got.size(), 6);
        QCOMPARE(progress.size(), 2);
        for (int i = 0; i < 6; ++i) {
            QCOMPARE(got[i].qtType, m.events[i % 3].qtType);
        }
        // Timing: second event >= 60 ms after the first; round 2 starts after the gap.
        QVERIFY2(at[1] - at[0] >= 55, qPrintable(QString::number(at[1] - at[0])));
        QVERIFY2(at[3] - at[2] >= MacroPlayer::kRepeatGapMs - 5, qPrintable(QString::number(at[3] - at[2])));
        QVERIFY(at[5] >= 2 * 120 + MacroPlayer::kRepeatGapMs - 10);
    }

    void playerSpeed()
    {
        Macro m;
        m.name = "fast";
        m.events << mouse(0, QEvent::MouseButtonPress, 0.1, 0.1, Qt::LeftButton)
                 << mouse(400, QEvent::MouseButtonRelease, 0.1, 0.1, 0);
        MacroPlayer player;
        QElapsedTimer clock;
        QSignalSpy done(&player, &MacroPlayer::finished);
        clock.start();
        QVERIFY(player.play(m, 1, 4.0, [](const MacroEvent &) {}));
        QVERIFY(done.wait(3000));
        QVERIFY2(clock.elapsed() < 300, qPrintable(QString::number(clock.elapsed()))); // 400 ms / 4
    }

    void playerStopReleasesTouchAndKeys()
    {
        Macro m;
        m.name = "drag";
        MacroEvent key;
        key.t = 0;
        key.kind = MacroEvent::Kind::Key;
        key.qtType = QEvent::KeyPress;
        key.key = Qt::Key_Shift;
        m.events << key << mouse(0, QEvent::MouseButtonPress, 0.4, 0.4, Qt::LeftButton)
                 << mouse(50, QEvent::MouseMove, 0.5, 0.6, Qt::LeftButton)
                 << mouse(5000, QEvent::MouseButtonRelease, 0.5, 0.6, 0);
        MacroPlayer player;
        QList<MacroEvent> got;
        QSignalSpy done(&player, &MacroPlayer::finished);
        QVERIFY(player.play(m, 1, 1.0, [&](const MacroEvent &e) { got << e; }));
        QTest::qWait(150);
        player.stop();
        QCOMPARE(done.size(), 1);
        QCOMPARE(done.first().first().toBool(), false);
        QVERIFY(!player.isPlaying());
        // key press, touch down, move, then synthetic touch up + key up
        QCOMPARE(got.size(), 5);
        QCOMPARE(got[3].kind, MacroEvent::Kind::Mouse);
        QCOMPARE(got[3].qtType, int(QEvent::MouseButtonRelease));
        QCOMPARE(got[3].buttons, 0);
        QVERIFY(qFuzzyCompare(got[3].x, 0.5));
        QCOMPARE(got[4].kind, MacroEvent::Kind::Key);
        QCOMPARE(got[4].qtType, int(QEvent::KeyRelease));
        QCOMPARE(got[4].key, int(Qt::Key_Shift));
    }

    void playerEndMidDragReleases()
    {
        Macro m;
        m.name = "cut";
        m.events << mouse(0, QEvent::MouseButtonPress, 0.4, 0.4, Qt::LeftButton)
                 << mouse(20, QEvent::MouseMove, 0.5, 0.5, Qt::LeftButton);
        MacroPlayer player;
        QList<MacroEvent> got;
        QSignalSpy done(&player, &MacroPlayer::finished);
        QVERIFY(player.play(m, 1, 1.0, [&](const MacroEvent &e) { got << e; }));
        QVERIFY(done.wait(2000));
        QCOMPARE(got.size(), 3);
        QCOMPARE(got.last().qtType, int(QEvent::MouseButtonRelease));
    }

    // ---- Schedules ----
    void scheduleDaily()
    {
        ScheduledTask t;
        t.mode = ScheduledTask::Mode::Daily;
        t.dailyAt = QTime(8, 0);
        const QDate d(2026, 11, 28);
        QVERIFY(t.isDue(QDateTime(d, QTime(7, 59, 50)), QDateTime(d, QTime(8, 0, 5))));
        QVERIFY(t.isDue(QDateTime(d, QTime(7, 59, 50)), QDateTime(d, QTime(8, 0, 0)))); // inclusive end
        QVERIFY(!t.isDue(QDateTime(d, QTime(8, 0, 0)), QDateTime(d, QTime(8, 0, 15)))); // exclusive start
        QVERIFY(!t.isDue(QDateTime(d, QTime(9, 0)), QDateTime(d, QTime(9, 0, 15))));
        QCOMPARE(t.nextRun(QDateTime(d, QTime(9, 0))), QDateTime(d.addDays(1), QTime(8, 0)));
        QCOMPARE(t.nextRun(QDateTime(d, QTime(7, 0))), QDateTime(d, QTime(8, 0)));

        // Window across midnight
        ScheduledTask late = t;
        late.dailyAt = QTime(23, 59, 59);
        QVERIFY(late.isDue(QDateTime(d, QTime(23, 59, 50)), QDateTime(d.addDays(1), QTime(0, 0, 5))));
        ScheduledTask early = t;
        early.dailyAt = QTime(0, 0);
        QVERIFY(early.isDue(QDateTime(d, QTime(23, 59, 50)), QDateTime(d.addDays(1), QTime(0, 0, 5))));

        t.enabled = false;
        QVERIFY(!t.isDue(QDateTime(d, QTime(7, 59)), QDateTime(d, QTime(8, 1))));
        QVERIFY(!t.nextRun(QDateTime(d, QTime(7, 0))).isValid());
    }

    void schedulerOnceAndMissed()
    {
        const QDate d(2026, 11, 28);
        Scheduler s;
        ScheduledTask once;
        once.id = "once";
        once.mode = ScheduledTask::Mode::Once;
        once.onceAt = QDateTime(d, QTime(10, 0));
        ScheduledTask missed;
        missed.id = "missed";
        missed.mode = ScheduledTask::Mode::Once;
        missed.onceAt = QDateTime(d, QTime(9, 0)); // before the program "started"
        s.setTasks({once, missed});
        QSignalSpy due(&s, &Scheduler::taskDue);

        s.check(QDateTime(d, QTime(9, 30))); // first check = program start
        QCOMPARE(due.size(), 0);             // 09:00 was missed -> skipped
        s.check(QDateTime(d, QTime(9, 59, 50)));
        QCOMPARE(due.size(), 0);
        s.check(QDateTime(d, QTime(10, 0, 5)));
        QCOMPARE(due.size(), 1);
        QCOMPARE(due.first().first().toString(), QString("once"));
        QVERIFY(!s.find("once")->enabled); // one-shot disables itself
        s.check(QDateTime(d, QTime(10, 0, 20)));
        QCOMPARE(due.size(), 1);
        QVERIFY(!s.find("once")->nextRun(QDateTime(d, QTime(10, 1))).isValid());
    }

    // ---- Settings storage ----
    void settingsGroupsAndSchedules()
    {
        PandaSettings &ps = PandaSettings::instance();
        QVERIFY(PandaSettings::dataDir().startsWith(m_data.path()));
        ps.setGroup(QString::fromUtf8("Masa 1"), {"A1", "B2"});
        ps.setGroup("Masa 2", {"192.168.1.5:5555"});
        auto g = ps.groups();
        QCOMPARE(g.size(), 2);
        QCOMPARE(g.value(QString::fromUtf8("Masa 1")), (QStringList{"A1", "B2"}));
        ps.setGroup("Masa 2", {"C3"}); // overwrite
        ps.removeGroup(QString::fromUtf8("Masa 1"));
        g = ps.groups();
        QCOMPARE(g.keys(), QStringList{"Masa 2"});
        QCOMPARE(g.value("Masa 2"), QStringList{"C3"});
        QCOMPARE(ps.pushDir(), QString("/sdcard/Download/"));
        ps.setPushDir("/sdcard/x");
        QCOMPARE(ps.pushDir(), QString("/sdcard/x/"));

        ScheduledTask a;
        a.id = "a";
        a.macro = QString::fromUtf8("Günlük giriş");
        a.target = "group:Masa 2";
        a.mode = ScheduledTask::Mode::Daily;
        a.dailyAt = QTime(7, 30);
        a.repeat = 3;
        ScheduledTask b;
        b.id = "b";
        b.mode = ScheduledTask::Mode::Once;
        b.onceAt = QDateTime(QDate(2026, 12, 1), QTime(12, 0));
        b.enabled = false;
        ScheduledTask::save(ps.raw(), {a, b});
        const auto back = ScheduledTask::load(ps.raw());
        QCOMPARE(back.size(), 2);
        QCOMPARE(back[0].macro, a.macro);
        QCOMPARE(back[0].target, a.target);
        QCOMPARE(back[0].dailyAt, a.dailyAt);
        QCOMPARE(back[0].repeat, 3);
        QCOMPARE(back[1].mode, ScheduledTask::Mode::Once);
        QCOMPARE(back[1].onceAt, b.onceAt);
        QCOMPARE(back[1].enabled, false);
    }
};

QTEST_GUILESS_MAIN(TestPandaX)
#include "tst_pandax.moc"
