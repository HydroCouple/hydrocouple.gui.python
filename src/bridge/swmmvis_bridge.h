/**
 * @file swmmvis_bridge.h
 * @brief C interface between the SWMMVis Automation plugin and its Python bridge library.
 * @details The bridge library is the only part of the plugin that links CPython. The plugin
 * loads it on first use, after loading the bundled libpython with global symbol visibility, and
 * resolves these functions by name. The interpreter starts once and is never finalized, so a
 * second start only replaces the host callbacks.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#pragma once
#include <stddef.h>

#if defined(_WIN32)
#define SWMMVIS_BRIDGE_EXPORT __declspec(dllexport)
#else
#define SWMMVIS_BRIDGE_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Version of swmmvis_bridge_host this header describes. */
#define SWMMVIS_BRIDGE_VERSION 1

/** @brief Receiver of text written with `_swmmvis.write()`; called with the GIL held. */
typedef void (*swmmvis_bridge_write_fn)(void *context, const char *utf8, size_t size);

/** @brief Values the plugin passes when it starts the interpreter. */
typedef struct swmmvis_bridge_host {
    int version;                   /**< SWMMVIS_BRIDGE_VERSION. */
    const char *python_home;       /**< UTF-8 runtime root holding bin/ and lib/. */
    void *context;                 /**< Passed back to write. */
    swmmvis_bridge_write_fn write; /**< Receiver of `_swmmvis.write()` text; may be null. */
} swmmvis_bridge_host;

/** @brief Start the interpreter on first call, or replace the host callbacks on later calls.
 * @param[in] host Runtime root and callbacks, copied.
 * @param[out] started_now Optional; 1 when this call started the interpreter, otherwise 0.
 * @param[out] error Reason on failure, NUL-terminated. @param[in] error_size Capacity of error.
 * @return 0 on success. */
SWMMVIS_BRIDGE_EXPORT int swmmvis_bridge_start(const swmmvis_bridge_host *host, int *started_now,
                                               char *error, size_t error_size);
/** @brief Return `ENGINE_ABI_TAG` from `openswmm/_external_engine.py` without importing openswmm.
 * @details Reads and executes that one file, so neither the package nor its extensions load. A
 * missing file means a self-contained build that carries its own engine; that is an error.
 * @param[out] tag Tag, NUL-terminated. @param[in] tag_size Capacity of tag.
 * @param[out] error Reason on failure. @param[in] error_size Capacity of error.
 * @return 0 on success. */
SWMMVIS_BRIDGE_EXPORT int swmmvis_bridge_marker_abi_tag(char *tag, size_t tag_size, char *error,
                                                        size_t error_size);
/** @brief Return `openswmm.engine.abi_tag()`, importing the bindings if needed.
 * @param[out] tag Tag, NUL-terminated. @param[in] tag_size Capacity of tag.
 * @param[out] error Reason on failure. @param[in] error_size Capacity of error.
 * @return 0 on success. */
SWMMVIS_BRIDGE_EXPORT int swmmvis_bridge_engine_abi_tag(char *tag, size_t tag_size, char *error,
                                                        size_t error_size);
/** @brief Execute Python source in `__main__` on the calling thread.
 * @param[in] source UTF-8 source. @param[out] error Exception text on failure.
 * @param[in] error_size Capacity of error. @return 0 on success. */
SWMMVIS_BRIDGE_EXPORT int swmmvis_bridge_run(const char *source, char *error, size_t error_size);
/** @brief Drop the host callbacks, so no call reaches a plugin that is being unloaded. */
SWMMVIS_BRIDGE_EXPORT void swmmvis_bridge_detach(void);

/** @brief Function-pointer types the plugin resolves with dlsym or GetProcAddress. */
typedef int (*swmmvis_bridge_start_fn)(const swmmvis_bridge_host *, int *, char *, size_t);
typedef int (*swmmvis_bridge_marker_abi_tag_fn)(char *, size_t, char *, size_t);
typedef int (*swmmvis_bridge_engine_abi_tag_fn)(char *, size_t, char *, size_t);
typedef int (*swmmvis_bridge_run_fn)(const char *, char *, size_t);
typedef void (*swmmvis_bridge_detach_fn)(void);

#ifdef __cplusplus
}
#endif
