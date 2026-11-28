// pandaX: settings of the grid application (stream defaults, auto connect,
// groups, schedules). Stored in pandax.ini next to QtScrcpy's config.ini.
// New file (not part of upstream QtScrcpy).
#ifndef PANDASETTINGS_H
#define PANDASETTINGS_H

#include <QMap>
#include <QSettings>
#include <QString>
#include <QStringList>

class PandaSettings
{
public:
    static PandaSettings &instance();

    // Folder for pandax.ini and macros. PANDAX_DATA_DIR overrides it (tests).
    static QString dataDir();
    QString macroDir() const;

    // Grid stream (plan 3.4 / 3.6 #8)
    int gridMaxSize() const;
    void setGridMaxSize(int v);
    int gridBitRateMbps() const;
    void setGridBitRateMbps(int v);
    int gridMaxFps() const;
    void setGridMaxFps(int v);

    // Phone screen stays off while mirrored (less heat and battery use).
    bool keepScreenOff() const;
    void setKeepScreenOff(bool v);

    // Window state remembered between launches
    int uiTileWidth() const;
    void setUiTileWidth(int v);
    QString uiFilter() const;          // all / usb / wifi / problem
    void setUiFilter(const QString &v);
    QString uiGroup() const;           // group filter, empty = all phones
    void setUiGroup(const QString &v);
    QByteArray uiGeometry() const;
    void setUiGeometry(const QByteArray &v);

    // Connection
    bool autoConnect() const;          // poll adb and connect new phones
    void setAutoConnect(bool v);
    bool autoReconnect() const;        // reconnect phones that dropped
    void setAutoReconnect(bool v);

    // Batch adb
    int batchConcurrency() const;
    void setBatchConcurrency(int v);
    QString pushDir() const;           // must end with '/'
    void setPushDir(const QString &v);

    // Groups: name -> serials
    QMap<QString, QStringList> groups() const;
    void setGroup(const QString &name, const QStringList &serials);
    void removeGroup(const QString &name);

    // Raw access for other pandaX stores (schedules).
    QSettings &raw() { return m_settings; }

private:
    PandaSettings();
    mutable QSettings m_settings; // QSettings array reads are non-const
};

#endif // PANDASETTINGS_H
