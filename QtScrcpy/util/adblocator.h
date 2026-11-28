// pandaX: choose which adb.exe to use. If another program (e.g. Panda) already
// runs its own adb server, pandaX uses that same adb executable: two different
// adb versions on one PC keep killing each other's server, the phones flicker
// away and adb calls hang. New file (not part of upstream QtScrcpy).
#ifndef ADBLOCATOR_H
#define ADBLOCATOR_H

#include <QString>

namespace AdbLocator {

// Full path of a running adb.exe that is not in `ownDir`, or empty.
QString findForeignRunningAdb(const QString &ownDir);

// What was chosen at startup (for the status bar).
void setChoice(const QString &path, bool foreign);
QString chosenPath();
bool usingForeignAdb();

} // namespace AdbLocator

#endif // ADBLOCATOR_H
