/**
 * @file RuntimeLayout.cpp
 * @brief Runtime paths and this library's own location.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "RuntimeLayout.hpp"

#include <QDir>
#include <QFileInfo>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace SwmmvisAutomation
{
RuntimeLayout RuntimeLayout::beside(const QString &pluginFile, const QString &libpythonRelative,
                                    const QString &bridgeFileName)
{
    RuntimeLayout layout;
    layout.root = QFileInfo(pluginFile).absoluteDir().filePath(QStringLiteral("swmmvis_python"));
    layout.pythonHome = QDir(layout.root).filePath(QStringLiteral("python"));
    layout.libpython = QDir(layout.pythonHome).filePath(libpythonRelative);
    layout.bridge = QDir(layout.root).filePath(bridgeFileName);
    return layout;
}
QStringList RuntimeLayout::missing() const
{
    QStringList absent;
    for (const auto &path : {libpython, bridge})
        if (!QFileInfo(path).isFile())
            absent.append(path);
    return absent;
}
QString currentLibraryPath()
{
#if defined(_WIN32)
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&currentLibraryPath), &module))
        return {};
    wchar_t path[MAX_PATH * 4];
    const DWORD size = GetModuleFileNameW(module, path, DWORD(std::size(path)));
    return size ? QString::fromWCharArray(path, int(size)) : QString();
#else
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void *>(&currentLibraryPath), &info) || !info.dli_fname)
        return {};
    return QFileInfo(QString::fromLocal8Bit(info.dli_fname)).absoluteFilePath();
#endif
}
}
