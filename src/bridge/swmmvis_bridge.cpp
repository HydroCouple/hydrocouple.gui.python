/**
 * @file swmmvis_bridge.cpp
 * @brief The embedded interpreter and the built-in `_swmmvis` module.
 * @details The interpreter runs isolated (no environment variables, no user site) from the bundled
 * runtime, or from a `venv` made from it, and installs no signal handlers. After it starts, the starting thread releases the GIL;
 * every later call takes it with PyGILState_Ensure, so calls may come from any thread. The
 * interpreter is never finalized. `_swmmvis` has four functions: `write(text)` appends text to the
 * plugin's Output; `call(method, arguments)` passes a JSON call to the plugin with the GIL released
 * and returns `(status, text)`; `run_on_gui(function)` runs a callable on the application's GUI
 * thread and returns its result or raises its exception; `attach_participant(participant,
 * interval)` hands a run participant to the plugin. The plugin then calls the participant on a
 * run's thread through swmmvis_bridge_participant_call().
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include "swmmvis_bridge.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

namespace
{
swmmvis_bridge_host gHost{}; ///< Host callbacks; read and replaced with the GIL held.
bool gStarted = false;

void copyText(const std::string &text, char *out, size_t size)
{
    if (out && size) {
        const size_t n = std::min(text.size(), size - 1);
        std::memcpy(out, text.data(), n);
        out[n] = '\0';
    }
}
int fail(const std::string &text, char *error, size_t size)
{
    copyText(text, error, size);
    return 1;
}
/** @brief Take the pending exception as "Type: message". The GIL must be held. */
std::string takeException()
{
    PyObject *exception = PyErr_GetRaisedException();
    if (!exception)
        return "unknown Python error";
    std::string text = Py_TYPE(exception)->tp_name;
    if (PyObject *message = PyObject_Str(exception)) {
        const char *utf8 = PyUnicode_AsUTF8(message);
        if (utf8 && *utf8)
            text += std::string(": ") + utf8;
        Py_DECREF(message);
    }
    PyErr_Clear();
    Py_DECREF(exception);
    return text;
}
/** @brief Holds the GIL for its scope. */
struct Gil {
    PyGILState_STATE state = PyGILState_Ensure();
    ~Gil() { PyGILState_Release(state); }
};

PyObject *write(PyObject *, PyObject *args)
{
    const char *text = nullptr;
    Py_ssize_t size = 0;
    if (!PyArg_ParseTuple(args, "s#:write", &text, &size))
        return nullptr;
    if (gHost.write)
        gHost.write(gHost.context, text, size_t(size));
    Py_RETURN_NONE;
}
void appendReply(void *context, const char *utf8, size_t size)
{
    static_cast<std::string *>(context)->append(utf8, size);
}
PyObject *call(PyObject *, PyObject *args)
{
    const char *method = nullptr;
    const char *arguments = nullptr;
    Py_ssize_t size = 0;
    if (!PyArg_ParseTuple(args, "ss#:call", &method, &arguments, &size))
        return nullptr;
    const auto handler = gHost.call;
    void *const context = gHost.context;
    if (!handler) {
        PyErr_SetString(PyExc_RuntimeError, "SWMMVis Automation is not attached");
        return nullptr;
    }
    std::string reply;
    // The handler may wait for the GUI thread, which may need the GIL meanwhile.
    PyThreadState *saved = PyEval_SaveThread();
    const int status = handler(context, method, arguments, size_t(size), &appendReply, &reply);
    PyEval_RestoreThread(saved);
    return Py_BuildValue("(is#)", status, reply.data(), Py_ssize_t(reply.size()));
}
/** @brief A callable to run on the GUI thread, and what it gave. */
struct GuiCall {
    PyObject *callable = nullptr;
    PyObject *result = nullptr;
    PyObject *exception = nullptr;
};
void runGuiCall(void *payload)
{
    Gil gil;
    auto *call = static_cast<GuiCall *>(payload);
    call->result = PyObject_CallNoArgs(call->callable);
    if (!call->result)
        call->exception = PyErr_GetRaisedException();
}
PyObject *runOnGui(PyObject *, PyObject *callable)
{
    const auto handler = gHost.run_on_gui;
    void *const context = gHost.context;
    if (!handler) {
        PyErr_SetString(PyExc_RuntimeError, "SWMMVis Automation is not attached");
        return nullptr;
    }
    GuiCall call;
    call.callable = Py_NewRef(callable);
    PyThreadState *saved = PyEval_SaveThread();
    const int status = handler(context, &runGuiCall, &call);
    PyEval_RestoreThread(saved);
    Py_DECREF(call.callable);
    if (status != 0) {
        PyErr_SetString(PyExc_RuntimeError,
                        status == 2 ? "SWMMVis calls are not available inside a run participant; "
                                      "use run.log() or act after the run"
                                    : "SWMMVis could not run the call on its GUI thread");
        return nullptr;
    }
    if (call.exception) {
        PyErr_SetRaisedException(call.exception);
        return nullptr;
    }
    return call.result;
}
PyObject *attachParticipant(PyObject *, PyObject *args)
{
    PyObject *participant = nullptr;
    double interval = 0.;
    if (!PyArg_ParseTuple(args, "Od:attach_participant", &participant, &interval))
        return nullptr;
    const auto handler = gHost.attach_participant;
    void *const context = gHost.context;
    if (!handler) {
        PyErr_SetString(PyExc_RuntimeError, "SWMMVis Automation is not attached");
        return nullptr;
    }
    std::string reply;
    Py_INCREF(participant); // owned by the plugin once attached
    PyThreadState *saved = PyEval_SaveThread();
    const int status = handler(context, participant, interval, &appendReply, &reply);
    PyEval_RestoreThread(saved);
    if (status != 0)
        Py_DECREF(participant);
    return Py_BuildValue("(is#)", status, reply.data(), Py_ssize_t(reply.size()));
}
PyObject *registerUi(PyObject *, PyObject *args)
{
    const char *kind = nullptr;
    PyObject *object = nullptr;
    const char *spec = nullptr;
    if (!PyArg_ParseTuple(args, "sOs:register_ui", &kind, &object, &spec))
        return nullptr;
    const auto handler = gHost.register_ui;
    void *const context = gHost.context;
    if (!handler) {
        PyErr_SetString(PyExc_RuntimeError, "SWMMVis Automation is not attached");
        return nullptr;
    }
    std::string reply;
    Py_INCREF(object); // owned by the plugin once registered
    // The handler may call back into Python (a dock's create()), which takes the GIL again.
    PyThreadState *saved = PyEval_SaveThread();
    const int status = handler(context, kind, object, spec, &appendReply, &reply);
    PyEval_RestoreThread(saved);
    if (status != 0)
        Py_DECREF(object);
    return Py_BuildValue("(is#)", status, reply.data(), Py_ssize_t(reply.size()));
}
/** @brief Write the pending exception's traceback to Output; return "Type: message". */
std::string reportException()
{
    PyObject *exception = PyErr_GetRaisedException();
    if (!exception)
        return "unknown Python error";
    if (PyObject *module = PyImport_ImportModule("traceback")) {
        if (PyObject *lines = PyObject_CallMethod(module, "format_exception", "O", exception)) {
            PyObject *empty = PyUnicode_FromString("");
            PyObject *text = empty ? PyUnicode_Join(empty, lines) : nullptr;
            const char *utf8 = text ? PyUnicode_AsUTF8(text) : nullptr;
            if (utf8 && gHost.write)
                gHost.write(gHost.context, utf8, std::strlen(utf8));
            Py_XDECREF(text);
            Py_XDECREF(empty);
            Py_DECREF(lines);
        }
        Py_DECREF(module);
    }
    PyErr_Clear();
    PyErr_SetRaisedException(exception);
    return takeException();
}
PyMethodDef methods[] = {
    {"write", write, METH_VARARGS,
     PyDoc_STR("write(text)\n--\n\nAppend text to SWMMVis Automation's Output.")},
    {"call", call, METH_VARARGS,
     PyDoc_STR("call(method, arguments)\n--\n\nCall SWMMVis with JSON arguments; return "
               "(status, text): 0 and a JSON result, or an error status and its text.")},
    {"run_on_gui", runOnGui, METH_O,
     PyDoc_STR("run_on_gui(function)\n--\n\nCall function() on SWMMVis's GUI thread and return "
               "its result, or raise its exception.")},
    {"register_ui", registerUi, METH_VARARGS,
     PyDoc_STR("register_ui(kind, object, spec)\n--\n\nAdd a Python extension's contribution to "
               "SWMMVis's window; return (status, text): 0 and a JSON result, or 1 and the "
               "reason.")},
    {"attach_participant", attachParticipant, METH_VARARGS,
     PyDoc_STR("attach_participant(participant, interval)\n--\n\nCall participant in every run "
               "of the active model; return (status, text): 0 and a JSON result, or 1 and the "
               "reason.")},
    {nullptr, nullptr, 0, nullptr}};
PyModuleDef moduleDefinition = {PyModuleDef_HEAD_INIT,
                                "_swmmvis",
                                PyDoc_STR("SWMMVis host bridge."),
                                -1,
                                methods,
                                nullptr,
                                nullptr,
                                nullptr,
                                nullptr};
PyObject *initModule()
{
    return PyModule_Create(&moduleDefinition);
}
/** @brief Reads the marker the way the build's StageRuntime.cmake does: find the package without
 * importing it, then execute only `_external_engine.py`. */
const char *const markerSource =
    "def _marker_abi_tag():\n"
    "    import importlib.util, os\n"
    "    spec = importlib.util.find_spec('openswmm')\n"
    "    if spec is None or not spec.submodule_search_locations:\n"
    "        raise ImportError('openswmm is not installed in the bundled runtime')\n"
    "    path = os.path.join(spec.submodule_search_locations[0], '_external_engine.py')\n"
    "    if not os.path.isfile(path):\n"
    "        raise ImportError(path + ' is missing: this openswmm carries its own engine')\n"
    "    scope = {}\n"
    "    with open(path, encoding='utf-8') as file:\n"
    "        exec(compile(file.read(), path, 'exec'), scope)\n"
    "    return scope['ENGINE_ABI_TAG']\n";
/** @brief Copy a str result into tag; consumes value. The GIL must be held. */
int takeText(PyObject *value, const char *what, char *tag, size_t tagSize, char *error,
             size_t errorSize)
{
    Py_ssize_t size = 0;
    const char *utf8 = PyUnicode_Check(value) ? PyUnicode_AsUTF8AndSize(value, &size) : nullptr;
    if (!utf8) {
        PyErr_Clear();
        Py_DECREF(value);
        return fail(std::string(what) + " did not return text", error, errorSize);
    }
    const std::string text(utf8, size_t(size));
    Py_DECREF(value);
    copyText(text, tag, tagSize);
    return 0;
}
}

extern "C" {
int swmmvis_bridge_start(const swmmvis_bridge_host *host, int *startedNow, char *error,
                         size_t errorSize)
{
    if (startedNow)
        *startedNow = 0;
    if (!host || host->version != SWMMVIS_BRIDGE_VERSION || !host->python_home)
        return fail("Unsupported bridge host description", error, errorSize);
    if (gStarted) {
        Gil gil;
        gHost = *host;
        gHost.python_home = nullptr;
        gHost.environment = nullptr;
        return 0;
    }
    if (PyImport_AppendInittab("_swmmvis", &initModule) == -1)
        return fail("Cannot register the _swmmvis module", error, errorSize);
    const std::string home = host->python_home;
    const std::string environment = host->environment ? host->environment : "";
#if defined(_WIN32)
    const std::string executable =
        environment.empty() ? home + "\\python.exe" : environment + "\\Scripts\\python.exe";
#else
    const std::string executable =
        environment.empty() ? home + "/bin/python3" : environment + "/bin/python3";
#endif
    PyConfig config;
    PyConfig_InitIsolatedConfig(&config);
    // The runtime may be signed or read-only: never write bytecode into it (or beside scripts).
    config.write_bytecode = 0;
    PyStatus status = PyStatus_Ok();
    // In an environment, CPython finds the base from pyvenv.cfg beside the executable, puts the
    // environment's packages first and sets sys.executable to the environment's python, which
    // multiprocessing then starts. A home would turn that detection off.
    if (environment.empty())
        status = PyConfig_SetBytesString(&config, &config.home, home.c_str());
    if (!PyStatus_Exception(status))
        status = PyConfig_SetBytesString(&config, &config.executable, executable.c_str());
    if (!PyStatus_Exception(status))
        status = Py_InitializeFromConfig(&config);
    PyConfig_Clear(&config);
    if (PyStatus_Exception(status))
        return fail(std::string("Python did not start: ") + (status.func ? status.func : "") +
                        (status.func ? ": " : "") + (status.err_msg ? status.err_msg : ""),
                    error, errorSize);
    gHost = *host;
    gHost.python_home = nullptr;
    gHost.environment = nullptr;
    gStarted = true;
    if (startedNow)
        *startedNow = 1;
    PyEval_SaveThread();
    return 0;
}

int swmmvis_bridge_marker_abi_tag(char *tag, size_t tagSize, char *error, size_t errorSize)
{
    if (!gStarted)
        return fail("Python has not started", error, errorSize);
    Gil gil;
    PyObject *scope = PyDict_New();
    if (!scope)
        return fail(takeException(), error, errorSize);
    // PyRun_String adds __builtins__ to a globals dict that has none.
    PyObject *defined = PyRun_String(markerSource, Py_file_input, scope, scope);
    PyObject *function = defined ? PyDict_GetItemString(scope, "_marker_abi_tag") : nullptr;
    PyObject *value = function ? PyObject_CallNoArgs(function) : nullptr;
    Py_XDECREF(defined);
    Py_DECREF(scope);
    if (!value)
        return fail("Cannot read openswmm/_external_engine.py: " + takeException(), error,
                    errorSize);
    return takeText(value, "ENGINE_ABI_TAG", tag, tagSize, error, errorSize);
}

int swmmvis_bridge_engine_abi_tag(char *tag, size_t tagSize, char *error, size_t errorSize)
{
    if (!gStarted)
        return fail("Python has not started", error, errorSize);
    Gil gil;
    PyObject *module = PyImport_ImportModule("openswmm.engine");
    if (!module)
        return fail("import openswmm.engine failed: " + takeException(), error, errorSize);
    PyObject *value = PyObject_CallMethod(module, "abi_tag", nullptr);
    Py_DECREF(module);
    if (!value)
        return fail("openswmm.engine.abi_tag() failed: " + takeException(), error, errorSize);
    return takeText(value, "openswmm.engine.abi_tag()", tag, tagSize, error, errorSize);
}

int swmmvis_bridge_run(const char *source, char *error, size_t errorSize)
{
    if (!gStarted)
        return fail("Python has not started", error, errorSize);
    if (!source)
        return fail("No source", error, errorSize);
    Gil gil;
    PyObject *main = PyImport_AddModule("__main__");
    PyObject *globals = main ? PyModule_GetDict(main) : nullptr;
    if (!globals)
        return fail(takeException(), error, errorSize);
    PyObject *result = PyRun_String(source, Py_file_input, globals, globals);
    if (!result)
        return fail(takeException(), error, errorSize);
    Py_DECREF(result);
    return 0;
}

unsigned long swmmvis_bridge_thread_ident(void)
{
    return PyThread_get_thread_ident();
}

int swmmvis_bridge_interrupt(unsigned long threadIdent)
{
    if (!gStarted || !threadIdent)
        return 0;
    Gil gil;
    return PyThreadState_SetAsyncExc(threadIdent, PyExc_KeyboardInterrupt);
}

const char *swmmvis_bridge_python_version(void)
{
    return Py_GetVersion();
}

int swmmvis_bridge_participant_call(void *participant, const char *method,
                                    const swmmvis_bridge_step *step, const char *outcome,
                                    char *error, size_t errorSize)
{
    if (!gStarted || !participant || !method || !step)
        return fail("the participant cannot be called", error, errorSize);
    Gil gil;
    // _Adapter._call returns None, or the text of a refusal; it raises what the participant
    // raised, after writing the traceback to Output.
    PyObject *result = PyObject_CallMethod(
        static_cast<PyObject *>(participant), "_call", "sKddss", method,
        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(step->engine)), step->seconds,
        step->dt, step->operation ? step->operation : "", outcome ? outcome : "");
    if (!result)
        return fail(takeException(), error, errorSize);
    int status = 0;
    if (result != Py_None) {
        Py_ssize_t size = 0;
        const char *utf8 =
            PyUnicode_Check(result) ? PyUnicode_AsUTF8AndSize(result, &size) : nullptr;
        status =
            fail(utf8 ? std::string(utf8, size_t(size)) : std::string("refused"), error, errorSize);
        PyErr_Clear();
    }
    Py_DECREF(result);
    return status;
}

void swmmvis_bridge_participant_release(void *participant)
{
    if (!gStarted || !participant)
        return;
    Gil gil;
    auto *object = static_cast<PyObject *>(participant);
    if (PyObject *result = PyObject_CallMethod(object, "_release", nullptr))
        Py_DECREF(result);
    else
        PyErr_Clear();
    Py_DECREF(object);
}

int swmmvis_bridge_object_call(void *object, const char *method, const char *arguments,
                               swmmvis_bridge_reply_fn reply, void *replyContext)
{
    std::string text;
    int status = 1;
    if (!gStarted || !object || !method) {
        text = "the Python object cannot be called";
    } else {
        Gil gil;
        PyObject *result = PyObject_CallMethod(static_cast<PyObject *>(object), "_swmmvis_call",
                                               "ss", method, arguments ? arguments : "{}");
        if (!result) {
            text = reportException();
        } else {
            Py_ssize_t size = 0;
            const char *utf8 =
                PyUnicode_Check(result) ? PyUnicode_AsUTF8AndSize(result, &size) : nullptr;
            if (utf8) {
                text.assign(utf8, size_t(size));
                status = 0;
            } else {
                PyErr_Clear();
                text = "_swmmvis_call did not return text";
            }
            Py_DECREF(result);
        }
    }
    if (reply)
        reply(replyContext, text.data(), text.size());
    return status;
}

void swmmvis_bridge_object_release(void *object)
{
    swmmvis_bridge_participant_release(object);
}

void swmmvis_bridge_detach(void)
{
    if (!gStarted) {
        gHost = {};
        return;
    }
    Gil gil;
    gHost.write = nullptr;
    gHost.call = nullptr;
    gHost.run_on_gui = nullptr;
    gHost.attach_participant = nullptr;
    gHost.register_ui = nullptr;
    gHost.context = nullptr;
}
}
