// pandaX: settings of the grid application. See pandasettings.h.
#include <QDir>
#include <QStandardPaths>

#include "pandasettings.h"

PandaSettings &PandaSettings::instance()
{
    static PandaSettings s;
    return s;
}

QString PandaSettings::dataDir()
{
    QString dir = QString::fromLocal8Bit(qgetenv("PANDAX_DATA_DIR"));
    if (dir.isEmpty()) {
        // Same folder QtScrcpy's Config uses for config.ini.
        dir = QString::fromLocal8Bit(qgetenv("QTSCRCPY_CONFIG_PATH"));
    }
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/config";
    }
    QDir().mkpath(dir);
    return dir;
}

PandaSettings::PandaSettings() : m_settings(dataDir() + "/pandax.ini", QSettings::IniFormat)
{
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
    m_settings.setIniCodec("UTF-8");
#endif
}

QString PandaSettings::macroDir() const
{
    const QString dir = dataDir() + "/macros";
    QDir().mkpath(dir);
    return dir;
}

int PandaSettings::gridMaxSize() const { return m_settings.value("grid/maxSize", 640).toInt(); }
void PandaSettings::setGridMaxSize(int v) { m_settings.setValue("grid/maxSize", v); }
int PandaSettings::gridBitRateMbps() const { return m_settings.value("grid/bitRateMbps", 2).toInt(); }
void PandaSettings::setGridBitRateMbps(int v) { m_settings.setValue("grid/bitRateMbps", v); }
int PandaSettings::gridMaxFps() const { return m_settings.value("grid/maxFps", 20).toInt(); }
void PandaSettings::setGridMaxFps(int v) { m_settings.setValue("grid/maxFps", v); }

bool PandaSettings::keepScreenOff() const { return m_settings.value("phone/keepScreenOff", false).toBool(); }
void PandaSettings::setKeepScreenOff(bool v) { m_settings.setValue("phone/keepScreenOff", v); }

int PandaSettings::uiTileWidth() const { return m_settings.value("ui/tileWidth", 180).toInt(); }
void PandaSettings::setUiTileWidth(int v) { m_settings.setValue("ui/tileWidth", v); }
QString PandaSettings::uiFilter() const { return m_settings.value("ui/filter", "all").toString(); }
void PandaSettings::setUiFilter(const QString &v) { m_settings.setValue("ui/filter", v); }
QString PandaSettings::uiGroup() const { return m_settings.value("ui/group").toString(); }
void PandaSettings::setUiGroup(const QString &v) { m_settings.setValue("ui/group", v); }
QByteArray PandaSettings::uiGeometry() const { return m_settings.value("ui/geometry").toByteArray(); }
void PandaSettings::setUiGeometry(const QByteArray &v) { m_settings.setValue("ui/geometry", v); }

bool PandaSettings::autoConnect() const { return m_settings.value("connect/auto", true).toBool(); }
void PandaSettings::setAutoConnect(bool v) { m_settings.setValue("connect/auto", v); }
bool PandaSettings::autoReconnect() const { return m_settings.value("connect/reconnect", true).toBool(); }
void PandaSettings::setAutoReconnect(bool v) { m_settings.setValue("connect/reconnect", v); }

int PandaSettings::batchConcurrency() const { return m_settings.value("batch/concurrency", 5).toInt(); }
void PandaSettings::setBatchConcurrency(int v) { m_settings.setValue("batch/concurrency", v); }

QString PandaSettings::pushDir() const
{
    QString d = m_settings.value("batch/pushDir", "/sdcard/Download/").toString().trimmed();
    if (d.isEmpty()) {
        d = "/sdcard/Download/";
    }
    if (!d.endsWith('/')) {
        d += '/';
    }
    return d;
}
void PandaSettings::setPushDir(const QString &v) { m_settings.setValue("batch/pushDir", v); }

QMap<QString, QStringList> PandaSettings::groups() const
{
    QMap<QString, QStringList> out;
    const int n = m_settings.beginReadArray("groups");
    for (int i = 0; i < n; ++i) {
        m_settings.setArrayIndex(i);
        const QString name = m_settings.value("name").toString();
        if (!name.isEmpty()) {
            out.insert(name, m_settings.value("serials").toStringList());
        }
    }
    m_settings.endArray();
    return out;
}

static void writeGroups(QSettings &s, const QMap<QString, QStringList> &groups)
{
    s.remove("groups");
    s.beginWriteArray("groups", groups.size());
    int i = 0;
    for (auto it = groups.cbegin(); it != groups.cend(); ++it, ++i) {
        s.setArrayIndex(i);
        s.setValue("name", it.key());
        s.setValue("serials", it.value());
    }
    s.endArray();
    s.sync();
}

void PandaSettings::setGroup(const QString &name, const QStringList &serials)
{
    auto g = groups();
    g.insert(name, serials);
    writeGroups(m_settings, g);
}

void PandaSettings::removeGroup(const QString &name)
{
    auto g = groups();
    g.remove(name);
    writeGroups(m_settings, g);
}
