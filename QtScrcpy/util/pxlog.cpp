// pandaX: diagnostics log. See pxlog.h.
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

#include "pandasettings.h"
#include "pxlog.h"

namespace PxLog {

QString filePath()
{
    return PandaSettings::dataDir() + "/pandax-log.txt";
}

void write(const QString &line)
{
    const QString path = filePath();
    if (QFileInfo(path).size() > 1024 * 1024) {
        const QString old = PandaSettings::dataDir() + "/pandax-log.old.txt";
        QFile::remove(old);
        QFile::rename(path, old);
    }
    QFile f(path);
    if (!f.open(QIODevice::Append | QIODevice::Text)) {
        return;
    }
    QTextStream out(&f);
    out.setCodec("UTF-8");
    out << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz") << "  " << line << "\n";
}

} // namespace PxLog
