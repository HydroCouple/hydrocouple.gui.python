/**
 * @file RuntimeLayout.hpp
 * @brief Where the bundled Python runtime and bridge sit for the plugin.
 * @details The runtime folder is a subfolder of the plugin's folder, so the host's plugin scan,
 * which does not descend into subfolders, never probes its libraries. In a macOS application
 * bundle it is Contents/Resources/swmmvis_python instead: codesign takes the runtime's dotted
 * folders (python3.13, tk9.0) for bundles when they sit in Contents/MacOS.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <QString>
#include <QStringList>

namespace SwmmvisAutomation
{
/** @brief Paths of the bundled runtime. */
struct RuntimeLayout {
    QString root;       ///< `<plugin folder>/swmmvis_python`, or the bundle's Resources one.
    QString pythonHome; ///< `<root>/python`, the CPython install.
    QString libpython;  ///< CPython shared library inside pythonHome.
    QString bridge;     ///< The bridge library inside root.

    /** @brief The runtime of a plugin file: beside it, else, for a plugin in an application
     * bundle's Contents/MacOS/plugins/gui, Contents/Resources/swmmvis_python; when neither
     * exists, beside it.
     * @param[in] pluginFile This plugin's library path.
     * @param[in] libpythonRelative CPython library path relative to pythonHome.
     * @param[in] bridgeFileName Bridge library file name. */
    static RuntimeLayout forPlugin(const QString &pluginFile, const QString &libpythonRelative,
                                   const QString &bridgeFileName);
    /** @brief Required files that do not exist. @return Absolute paths; empty when complete. */
    QStringList missing() const;
};
/** @brief Path of the library that contains this function; empty when unknown. */
QString currentLibraryPath();
}
