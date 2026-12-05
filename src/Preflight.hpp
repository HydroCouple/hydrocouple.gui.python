/**
 * @file Preflight.hpp
 * @brief Checks that the embedded Python uses the application's own engine.
 * @details Run when the interpreter starts: the `ENGINE_ABI_TAG` marker in
 * `openswmm/_external_engine.py` and `openswmm.engine.abi_tag()` must both equal the tag in the
 * application's manifest, and the process must hold exactly one engine image and at most one
 * OpenMP runtime. Engine images are counted as the GUI's extension conformance test counts them.
 * A failure disables Python and names both values.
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
/** @brief Shared libraries of interest loaded in this process. */
struct LoadedImages {
    bool counted = false; ///< False where this platform cannot list its loaded images.
    QStringList engine;   ///< OpenSWMM engine images (not the legacy engine).
    QStringList openMp;   ///< OpenMP runtimes.
    QStringList python;   ///< CPython shared libraries.
};

/** @brief Outcome of the interpreter-start check. */
struct PreflightResult {
    bool passed = false; ///< True when Python may be used.
    QString message;     ///< One line naming the values compared.
};

/** @brief Whether a file name is an OpenSWMM engine library (not the legacy engine). */
bool isEngineImage(const QString &fileName);
/** @brief Whether a file name is an OpenMP runtime library. */
bool isOpenMpImage(const QString &fileName);
/** @brief Whether a file name is a CPython shared library. */
bool isPythonImage(const QString &fileName);
/** @brief List the engine, OpenMP and CPython images loaded in this process. */
LoadedImages loadedImages();
/** @brief Compare the tags and image counts.
 * @param[in] hostAbiTag ExtensionHost::manifest().engineAbiTag.
 * @param[in] markerAbiTag `ENGINE_ABI_TAG` in `openswmm/_external_engine.py`.
 * @param[in] pythonAbiTag `openswmm.engine.abi_tag()` in the embedded interpreter; empty when
 * the bindings were not imported.
 * @param[in] images Images loaded after the bindings were imported. */
PreflightResult evaluatePreflight(const QString &hostAbiTag, const QString &markerAbiTag,
                                  const QString &pythonAbiTag, const LoadedImages &images);
}
