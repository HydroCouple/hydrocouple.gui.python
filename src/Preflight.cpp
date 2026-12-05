/**
 * @file Preflight.cpp
 * @brief Loaded-image listing and the interpreter-start check.
 * @details macOS lists images through dyld, Linux through dl_iterate_phdr and Windows through
 * EnumProcessModules. Only the macOS branch has been compiled and run.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "Preflight.hpp"

#include <QFileInfo>
#include <QRegularExpression>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#include <vector>
#elif defined(__linux__)
#include <link.h>
#endif

namespace SwmmvisAutomation
{
bool isEngineImage(const QString &fileName)
{
    // R1's conformance test (engineImageCount in the GUI's tests/extensions/modelconformance.cpp):
    // the file name starts with "libopenswmm.engine.". R1 does not count on Windows, where the
    // engine is openswmm.engine.dll.
    const auto name = QFileInfo(fileName).fileName();
#if defined(_WIN32)
    return name.startsWith(QLatin1String("openswmm.engine."), Qt::CaseInsensitive) ||
           name.startsWith(QLatin1String("libopenswmm.engine."), Qt::CaseInsensitive);
#else
    return name.startsWith(QLatin1String("libopenswmm.engine."));
#endif
}
bool isOpenMpImage(const QString &fileName)
{
    static const QRegularExpression pattern(
        QStringLiteral("^(libomp|libgomp|libiomp5|libiomp5md|vcomp[0-9]*)(\\.|$)"));
    return pattern.match(QFileInfo(fileName).fileName().toLower()).hasMatch();
}
bool isPythonImage(const QString &fileName)
{
    static const QRegularExpression pattern(QStringLiteral("^(libpython3|python3[0-9]+\\.dll$)"));
    return pattern.match(QFileInfo(fileName).fileName().toLower()).hasMatch();
}

namespace
{
void classify(const QString &path, LoadedImages *images)
{
    if (isEngineImage(path))
        images->engine.append(path);
    else if (isOpenMpImage(path))
        images->openMp.append(path);
    else if (isPythonImage(path))
        images->python.append(path);
}
#if defined(__linux__)
int collect(dl_phdr_info *info, size_t, void *data)
{
    if (info->dlpi_name && *info->dlpi_name)
        classify(QString::fromLocal8Bit(info->dlpi_name), static_cast<LoadedImages *>(data));
    return 0;
}
#endif
}

LoadedImages loadedImages()
{
    LoadedImages images;
#if defined(__APPLE__)
    for (uint32_t i = 0, n = _dyld_image_count(); i < n; ++i)
        if (const char *name = _dyld_get_image_name(i))
            classify(QString::fromUtf8(name), &images);
    images.counted = true;
#elif defined(_WIN32)
    DWORD needed = 0;
    if (EnumProcessModules(GetCurrentProcess(), nullptr, 0, &needed) && needed) {
        std::vector<HMODULE> modules(needed / sizeof(HMODULE));
        if (EnumProcessModules(GetCurrentProcess(), modules.data(),
                               DWORD(modules.size() * sizeof(HMODULE)), &needed)) {
            for (HMODULE module : modules) {
                wchar_t path[MAX_PATH * 4];
                const DWORD size = GetModuleFileNameW(module, path, DWORD(std::size(path)));
                if (size)
                    classify(QString::fromWCharArray(path, int(size)), &images);
            }
            images.counted = true;
        }
    }
#elif defined(__linux__)
    dl_iterate_phdr(&collect, &images);
    images.counted = true;
#endif
    return images;
}

PreflightResult evaluatePreflight(const QString &hostAbiTag, const QString &markerAbiTag,
                                  const QString &pythonAbiTag, const LoadedImages &images)
{
    if (hostAbiTag.isEmpty())
        return {false, QStringLiteral("The application's manifest has no engine ABI tag; Python "
                                      "openswmm was built for '%1'.")
                           .arg(markerAbiTag)};
    if (markerAbiTag != hostAbiTag)
        return {false, QStringLiteral("Engine ABI tags differ: the application uses '%1', Python "
                                      "openswmm was built for '%2' (openswmm/_external_engine.py).")
                           .arg(hostAbiTag, markerAbiTag)};
    if (pythonAbiTag != hostAbiTag)
        return {false, QStringLiteral("Engine ABI tags differ: the application uses '%1', Python "
                                      "openswmm uses '%2'.")
                           .arg(hostAbiTag, pythonAbiTag)};
    if (!images.counted)
        return {false, QStringLiteral("Cannot list the loaded engine images on this platform.")};
    if (images.engine.size() != 1)
        return {false, QStringLiteral("%1 engine images are loaded, expected 1: %2")
                           .arg(images.engine.size())
                           .arg(images.engine.join(QStringLiteral(", ")))};
    if (images.openMp.size() > 1)
        return {false, QStringLiteral("%1 OpenMP runtimes are loaded, expected at most 1: %2")
                           .arg(images.openMp.size())
                           .arg(images.openMp.join(QStringLiteral(", ")))};
    return {true, QStringLiteral("Engine ABI tag '%1' in the application, in Python's "
                                 "_external_engine marker and in openswmm.engine; one engine "
                                 "image: %2")
                      .arg(hostAbiTag, images.engine.constFirst())};
}
}
