// pandaX: simple settings window. The original QtScrcpy window stays
// reachable through "Gelişmiş ayarlar…". New file (not part of upstream).
#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>
#include <QPointer>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget *advancedWindow, QWidget *parent = nullptr);

signals:
    void settingsSaved();

private:
    void load();
    void save();

    QPointer<QWidget> m_advanced;
    QComboBox *m_maxSize = nullptr;
    QSpinBox *m_bitRate = nullptr;
    QComboBox *m_maxFps = nullptr;
    QCheckBox *m_autoConnect = nullptr;
    QCheckBox *m_autoReconnect = nullptr;
    QSpinBox *m_concurrency = nullptr;
    QLineEdit *m_pushDir = nullptr;
    QComboBox *m_language = nullptr;
};

#endif // SETTINGSDIALOG_H
