// pandaX: notice whether another program (e.g. Panda) runs its own adb.exe.
// Used for the status bar and the diagnostics log only; pandaX always uses
// its own adb client (Panda ships a modified adb). New file (not upstream).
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
