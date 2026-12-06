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
#define SWMMVIS_BRIDGE_VERSION 6

/** @brief Receiver of text written with `_swmmvis.write()`; called with the GIL held. */
typedef void (*swmmvis_bridge_write_fn)(void *context, const char *utf8, size_t size);
/** @brief Receives the text of a call's reply; the bridge copies it. */
typedef void (*swmmvis_bridge_reply_fn)(void *reply_context, const char *utf8, size_t size);
/** @brief Handler of `_swmmvis.call(method, arguments)`.
 * @details Called on the calling Python thread with the GIL released. Before returning, the
 * handler passes its reply to reply: on success a JSON object `{"result": value}`, otherwise the
 * error text.
 * @param[in] context swmmvis_bridge_host::context. @param[in] method UTF-8 method name.
 * @param[in] arguments UTF-8 JSON object. @param[in] arguments_size Bytes in arguments.
 * @param[in] reply Receiver of the reply. @param[in] reply_context Passed back to reply.
 * @return 0 on success; 1 when the application refused or could not complete the call; 2 when
 * the call needs the GUI thread and came from another thread. */
typedef int (*swmmvis_bridge_call_fn)(void *context, const char *method, const char *arguments,
                                      size_t arguments_size, swmmvis_bridge_reply_fn reply,
                                      void *reply_context);

/** @brief Runs `function(payload)` on the application's GUI thread and returns when it has run.
 * @details Called by `_swmmvis.run_on_gui()` with the GIL released; the function takes the GIL
 * itself. @return 0 once the function ran, nonzero when it could not be run. */
typedef int (*swmmvis_bridge_run_on_gui_fn)(void *context, void (*function)(void *payload),
                                            void *payload);

/** @brief Handler of `_swmmvis.attach_participant(participant, interval)`.
 * @details Called on the GUI thread with the GIL released. On success the plugin owns the
 * reference to participant and releases it with swmmvis_bridge_participant_release(); on failure
 * the bridge keeps it. Before returning, the handler passes its reply to reply: on success a JSON
 * object `{"result": {"id": …, "model": …}}`, otherwise the error text.
 * @param[in] context swmmvis_bridge_host::context. @param[in] participant New reference to the
 * Python adapter (`swmmvis.participants._Adapter`). @param[in] interval Simulated seconds.
 * @param[in] reply Receiver of the reply. @param[in] reply_context Passed back to reply.
 * @return 0 when attached, 1 when refused. */
typedef int (*swmmvis_bridge_attach_fn)(void *context, void *participant, double interval,
                                        swmmvis_bridge_reply_fn reply, void *reply_context);

/** @brief Handler of `_swmmvis.register_ui(kind, object, spec)`: a Python extension's
 * contribution to SWMMVis's window (package 2d).
 * @details Called on the GUI thread with the GIL released. On success the plugin owns the
 * reference to object and releases it with swmmvis_bridge_object_release(); on failure the bridge
 * keeps it. Before returning, the handler passes its reply to reply: on success a JSON object
 * `{"result": …}`, otherwise the error text.
 * @param[in] context swmmvis_bridge_host::context. @param[in] kind UTF-8 kind (`action`,
 * `ribbon`, `dock`, `preferences`, `selection`). @param[in] object New reference to the Python
 * object the plugin calls back. @param[in] spec UTF-8 JSON description.
 * @param[in] reply Receiver of the reply. @param[in] reply_context Passed back to reply.
 * @return 0 when registered, 1 when refused. */
typedef int (*swmmvis_bridge_register_ui_fn)(void *context, const char *kind, void *object,
                                             const char *spec, swmmvis_bridge_reply_fn reply,
                                             void *reply_context);

/** @brief Where a run is when it calls a participant (IRunParticipants' RunStep). */
typedef struct swmmvis_bridge_step {
    void *engine;          /**< Borrowed engine handle, valid only during the call. */
    double seconds;        /**< Simulated seconds since the run's start. */
    double dt;             /**< Step length in seconds; 0 outside a step. */
    const char *operation; /**< UTF-8 operation id of the run. */
} swmmvis_bridge_step;

/** @brief Values the plugin passes when it starts the interpreter. */
typedef struct swmmvis_bridge_host {
    int version;                   /**< SWMMVIS_BRIDGE_VERSION. */
    const char *python_home;       /**< UTF-8 runtime root holding bin/ and lib/. */
    void *context;                 /**< Passed back to write, call and run_on_gui. */
    swmmvis_bridge_write_fn write; /**< Receiver of `_swmmvis.write()` text; may be null. */
    swmmvis_bridge_call_fn call;   /**< Handler of `_swmmvis.call()`; may be null. */
    swmmvis_bridge_run_on_gui_fn
        run_on_gui; /**< Handler of `_swmmvis.run_on_gui()`; may be null. */
    /** UTF-8 folder of a `venv` made from python_home to start in; null or empty for the base.
     * Read only by the call that starts the interpreter. */
    const char *environment;
    swmmvis_bridge_attach_fn
        attach_participant; /**< Handler of `_swmmvis.attach_participant()`; may be null. */
    swmmvis_bridge_register_ui_fn
        register_ui; /**< Handler of `_swmmvis.register_ui()`; may be null. */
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
/** @brief Identity of the calling thread as Python names it (`threading.get_ident()`). */
SWMMVIS_BRIDGE_EXPORT unsigned long swmmvis_bridge_thread_ident(void);
/** @brief Raise KeyboardInterrupt in the Python code running on one thread, at its next bytecode.
 * @param[in] thread_ident Thread from swmmvis_bridge_thread_ident() on that thread.
 * @return Number of threads it was raised in: 0 when that thread runs no Python. */
SWMMVIS_BRIDGE_EXPORT int swmmvis_bridge_interrupt(unsigned long thread_ident);
/** @brief The interpreter's version text (`sys.version`). */
SWMMVIS_BRIDGE_EXPORT const char *swmmvis_bridge_python_version(void);
/** @brief Drop the host callbacks, so no call reaches a plugin that is being unloaded. */
SWMMVIS_BRIDGE_EXPORT void swmmvis_bridge_detach(void);
/** @brief Call a participant's method on the calling thread (a run's thread), taking the GIL.
 * @param[in] participant Reference passed to swmmvis_bridge_attach_fn.
 * @param[in] method `prepare`, `before_step`, `after_step` or `finish`.
 * @param[in] step The run. @param[in] outcome For `finish`: `succeeded`, `failed` or `cancelled`;
 * otherwise null. @param[out] error "Type: message" of a raised exception, or the reason
 * `prepare` refused the run; the traceback goes to Output. @param[in] error_size Capacity of
 * error. @return 0 on success, 1 when the method raised or `prepare` refused. */
SWMMVIS_BRIDGE_EXPORT int swmmvis_bridge_participant_call(void *participant, const char *method,
                                                          const swmmvis_bridge_step *step,
                                                          const char *outcome, char *error,
                                                          size_t error_size);
/** @brief Drop a participant reference, taking the GIL; its run objects go with it.
 * @param[in] participant Reference passed to swmmvis_bridge_attach_fn. */
SWMMVIS_BRIDGE_EXPORT void swmmvis_bridge_participant_release(void *participant);
/** @brief Call `object._swmmvis_call(method, arguments)` on the calling thread, taking the GIL.
 * @param[in] object Reference passed to swmmvis_bridge_register_ui_fn.
 * @param[in] method UTF-8 method name. @param[in] arguments UTF-8 JSON object.
 * @param[in] reply Receives the JSON text the method returned, or "Type: message" of the
 * exception it raised (the traceback goes to Output). @param[in] reply_context Passed to reply.
 * @return 0 on success, 1 when the method raised. */
SWMMVIS_BRIDGE_EXPORT int swmmvis_bridge_object_call(void *object, const char *method,
                                                     const char *arguments,
                                                     swmmvis_bridge_reply_fn reply,
                                                     void *reply_context);
/** @brief Drop a reference passed to swmmvis_bridge_register_ui_fn, taking the GIL; calls its
 * `_release()` first when it has one. @param[in] object The reference. */
SWMMVIS_BRIDGE_EXPORT void swmmvis_bridge_object_release(void *object);

/** @brief Function-pointer types the plugin resolves with dlsym or GetProcAddress. */
typedef int (*swmmvis_bridge_start_fn)(const swmmvis_bridge_host *, int *, char *, size_t);
typedef int (*swmmvis_bridge_marker_abi_tag_fn)(char *, size_t, char *, size_t);
typedef int (*swmmvis_bridge_engine_abi_tag_fn)(char *, size_t, char *, size_t);
typedef int (*swmmvis_bridge_run_fn)(const char *, char *, size_t);
typedef void (*swmmvis_bridge_detach_fn)(void);
typedef unsigned long (*swmmvis_bridge_thread_ident_fn)(void);
typedef int (*swmmvis_bridge_interrupt_fn)(unsigned long);
typedef const char *(*swmmvis_bridge_python_version_fn)(void);
typedef int (*swmmvis_bridge_participant_call_fn)(void *, const char *, const swmmvis_bridge_step *,
                                                  const char *, char *, size_t);
typedef void (*swmmvis_bridge_participant_release_fn)(void *);
typedef int (*swmmvis_bridge_object_call_fn)(void *, const char *, const char *,
                                             swmmvis_bridge_reply_fn, void *);
typedef void (*swmmvis_bridge_object_release_fn)(void *);

#ifdef __cplusplus
}
#endif
