// pandaX: settings shown in the window's side panel (was a dialog). The
// original QtScrcpy window stays reachable through "Gelişmiş ayarlar…".
// New file (not part of upstream QtScrcpy).
#ifndef SETTINGSPANEL_H
#define SETTINGSPANEL_H

#include <QPointer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;

class SettingsPanel : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsPanel(QWidget *advancedWindow, QWidget *parent = nullptr);

    void load();

signals:
    void settingsSaved();
    void keepScreenOffChanged(bool off);

private:
    void save();

    QPointer<QWidget> m_advanced;
    QComboBox *m_maxSize = nullptr;
    QSpinBox *m_bitRate = nullptr;
    QComboBox *m_maxFps = nullptr;
    QCheckBox *m_keepScreenOff = nullptr;
    QCheckBox *m_autoConnect = nullptr;
    QCheckBox *m_autoReconnect = nullptr;
    QSpinBox *m_concurrency = nullptr;
    QLineEdit *m_pushDir = nullptr;
    QComboBox *m_language = nullptr;
};

#endif // SETTINGSPANEL_H
