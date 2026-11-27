// pandaX: batch app management for the selected phones (install / uninstall /
// open / stop / clear data / push files) with a per-phone result table.
// New file (not part of upstream QtScrcpy).
#ifndef APPMANAGERPANEL_H
#define APPMANAGERPANEL_H

#include <QMap>
#include <QPair>
#include <QWidget>
#include <functional>

#include "batchadb.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSpinBox;
class QTableWidget;

class AppManagerPanel : public QWidget
{
    Q_OBJECT
public:
    // serial + display name of each selected phone
    using Phone = QPair<QString, QString>;
    using TargetProvider = std::function<QList<Phone>()>;

    explicit AppManagerPanel(TargetProvider targets, QWidget *parent = nullptr);

    // Install APKs / push other files to the given phones (used by drag & drop).
    void installOrPush(const QList<Phone> &phones, const QStringList &files);
    // Re-read concurrency / push folder from PandaSettings.
    void applySettings();

signals:
    void message(const QString &text);

private:
    void buildUi();
    QList<Phone> requireTargets();
    void chooseApks();
    void choosePushFiles();
    void refreshPackages();
    void runOnPackages(const QString &operation, std::function<QStringList(const QString &pkg)> args,
                       BatchAdb::Check check, bool confirm);
    QStringList selectedPackages() const;
    void applyFilter();

    void onJobAdded(int id);
    void onJobChanged(int id);
    void onJobsRemoved(const QList<int> &ids);
    void updateSummary();

    TargetProvider m_targets;
    BatchAdb m_batch;
    QMap<QString, QString> m_names; // serial -> display name for the table

    QLabel *m_targetHint = nullptr;
    QListWidget *m_packageList = nullptr;
    QLineEdit *m_filter = nullptr;
    QCheckBox *m_showSystem = nullptr;
    QLabel *m_packageSource = nullptr;
    QSpinBox *m_concurrency = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_summary = nullptr;
    QMap<int, int> m_rowOfJob;
    int m_listJobId = 0;
};

#endif // APPMANAGERPANEL_H
