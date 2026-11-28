// pandaX: stage 7 side panel - phone groups, macro record/play, scheduled
// tasks (plan 3.7). New file (not part of upstream QtScrcpy).
#ifndef AUTOMATIONPANEL_H
#define AUTOMATIONPANEL_H

#include <QWidget>
#include <functional>

#include "../macro/macroplayer.h"
#include "../macro/schedule.h"

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTableWidget;

class AutomationPanel : public QWidget
{
    Q_OBJECT
public:
    // What the panel needs from the grid window.
    struct Host {
        std::function<QStringList()> selectedSerials;
        std::function<QStringList()> allSerials;
        std::function<void(const QStringList &)> selectSerials;
        std::function<QSize(const QString &)> frameSizeOf; // invalid if not streaming
    };

    explicit AutomationPanel(Host host, QWidget *parent = nullptr);

    // Pages for the window's side drawer.
    QWidget *groupsPage() const { return m_groupsPage; }
    QWidget *automationPage() const { return m_automationPage; }

public slots:
    void refreshGroups();
    void refreshMacros();

signals:
    void message(const QString &text);
    void groupsChanged();

private:
    QWidget *buildGroupsTab();
    QWidget *buildMacrosTab();
    QWidget *buildSchedulesTab();

    // groups
    void saveSelectionAsGroup();
    void applyGroup(const QString &name);
    void refreshTargetCombos();
    QStringList resolveTarget(const QString &target) const;

    // macros
    QString selectedMacro() const;
    void toggleRecording();
    bool playMacro(const QString &name, const QString &target, int repeat, double speed, QString *why);
    void sendToPhones(const MacroEvent &e);
    void updatePlayUi();

    // schedules
    void loadSchedules();
    void saveSchedules();
    void refreshScheduleTable();
    void editSchedule(int row); // -1 = new
    void runTask(const QString &id);

    Host m_host;
    MacroPlayer m_player;
    QStringList m_playTargets;
    Scheduler m_scheduler;
    QString m_runningTaskId; // scheduled task whose macro is playing

    QWidget *m_groupsPage = nullptr;
    QWidget *m_automationPage = nullptr;
    QListWidget *m_groupList = nullptr;
    QListWidget *m_macroList = nullptr;
    QPushButton *m_recordBtn = nullptr;
    QPushButton *m_playBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QLabel *m_macroStatus = nullptr;
    QComboBox *m_playTarget = nullptr;
    QSpinBox *m_repeat = nullptr;
    QDoubleSpinBox *m_speed = nullptr;
    QTableWidget *m_taskTable = nullptr;
};

#endif // AUTOMATIONPANEL_H
