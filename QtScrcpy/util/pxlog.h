// pandaX: small diagnostics log (adb scans, connects, disconnects) written to
// pandax-log.txt next to pandax.ini, so problems on another PC can be sent as
// one file. Kept under ~1 MB (older half moves to pandax-log.old.txt).
// New file (not part of upstream QtScrcpy).
#ifndef PXLOG_H
#define PXLOG_H

#include <QString>

namespace PxLog {
void write(const QString &line);
QString filePath();
} // namespace PxLog

#endif // PXLOG_H
