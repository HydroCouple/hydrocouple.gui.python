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
RuntimeLayout RuntimeLayout::forPlugin(const QString &pluginFile, const QString &libpythonRelative,
                                       const QString &bridgeFileName)
{
    RuntimeLayout layout;
    const auto folder = QFileInfo(pluginFile).absoluteDir();
    layout.root = folder.filePath(QStringLiteral("swmmvis_python"));
    // In a macOS application bundle the runtime is Contents/Resources/swmmvis_python.
    const auto path = folder.absolutePath();
    const QString macos = QStringLiteral("/MacOS/plugins/gui");
    if (!QFileInfo(layout.root).isDir() && path.endsWith(QStringLiteral("/Contents") + macos)) {
        const auto resources =
            path.chopped(macos.size()) + QStringLiteral("/Resources/swmmvis_python");
        if (QFileInfo(resources).isDir())
            layout.root = resources;
    }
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
    if (!size)
        return {};
    // With Qt's separators, as the other branch and QCoreApplication name files.
    return QFileInfo(QString::fromWCharArray(path, int(size))).absoluteFilePath();
#else
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void *>(&currentLibraryPath), &info) || !info.dli_fname)
        return {};
    return QFileInfo(QString::fromLocal8Bit(info.dli_fname)).absoluteFilePath();
#endif
}
}
