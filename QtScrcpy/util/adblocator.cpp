// pandaX: choose which adb.exe to use. See adblocator.h.
#include <QDir>
#include <QFileInfo>

#include "adblocator.h"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <TlHelp32.h>
#endif

namespace {
QString g_path;
bool g_foreign = false;
} // namespace

namespace AdbLocator {

QString findForeignRunningAdb(const QString &ownDir)
{
#ifdef Q_OS_WIN
    const QString own = QDir::cleanPath(QDir(ownDir).absolutePath()).toLower();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return QString();
    }
    QString found;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (QString::fromWCharArray(pe.szExeFile).compare("adb.exe", Qt::CaseInsensitive) != 0) {
            continue;
        }
        HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
        if (!proc) {
            continue;
        }
        wchar_t buf[MAX_PATH * 2];
        DWORD len = sizeof(buf) / sizeof(buf[0]);
        if (QueryFullProcessImageNameW(proc, 0, buf, &len)) {
            const QString path = QString::fromWCharArray(buf, int(len));
            const QString dir = QDir::cleanPath(QFileInfo(path).absolutePath()).toLower();
            if (dir != own && QFileInfo(path).isFile()) {
                found = QDir::toNativeSeparators(path);
            }
        }
        CloseHandle(proc);
        if (!found.isEmpty()) {
            break;
        }
    }
    CloseHandle(snap);
    return found;
#else
    Q_UNUSED(ownDir);
    return QString();
#endif
}

void setChoice(const QString &path, bool foreign)
{
    g_path = path;
    g_foreign = foreign;
}

QString chosenPath()
{
    return g_path;
}

bool usingForeignAdb()
{
    return g_foreign;
}

} // namespace AdbLocator
