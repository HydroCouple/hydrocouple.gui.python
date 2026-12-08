# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The debugger inside SWMMVis's own interpreter, for debugged jobs.

A debugged job gets its own debugpy adapter, started by the plugin as for an isolated run; the
job's worker connects this interpreter to it (``connect``) and waits for the plugin's breakpoints
before the script runs. When the run ends the plugin disconnects and the adapter exits, which
disposes pydevd here, so the next debugged job connects afresh. The GUI thread is never traced
(``prepare``, ``exclude``): a breakpoint reached there would pause the window with nothing left to
resume it. The job's worker is the thread pydevd keeps the session for (``include``). A callable the script sends to the GUI thread (``inst.apply``) with breakpoints inside
it is reported (``note_gui_callback``), since those breakpoints do not pause.
"""
import os
import sys
import threading
import time

_noted = set()


def exclude(thread):
    """Keep pydevd from tracing or suspending thread: the marks it puts on its own daemon threads
    (``pydevd_daemon_thread.mark_as_pydevd_daemon_thread``)."""
    thread.pydev_do_not_trace = True
    thread.is_pydev_daemon_thread = True


def include(thread, name):
    """Make thread the program pydevd debugs: named as the Debug dock shows it and counted as a
    live user thread. A worker SWMMVis made is a daemon thread to Python, and pydevd ends a
    session, resuming what it paused, once no non-daemon user thread is alive (its
    ``CheckAliveThread``, every 0.2 s); the mark is pydevd's own for a forked process's main
    thread (``pydev_monkey._on_forked_process``)."""
    thread.name = name
    setattr(thread, "__pydevd_main_thread", True)


def prepare():
    """On the GUI thread, before a debugged job: that thread is excluded, debugpy is configured
    for an embedded interpreter (children of SWMMVis are not debuggees) and told not to warn about
    frozen modules."""
    exclude(threading.current_thread())
    os.environ.setdefault("PYDEVD_DISABLE_FILE_VALIDATION", "1")
    import debugpy  # noqa: T100

    debugpy.configure(subProcess=False)


def wait_until_disposed(timeout=10.0):
    """Wait until the last debugged job's debugger is gone. pydevd disposes itself on its own
    reader thread once its adapter has closed the socket, which is after the run ended;
    ``debugpy.connect`` while it still exists would reuse it ("already in debug mode") and never
    connect. RuntimeError after timeout seconds."""
    pydevd = sys.modules.get("pydevd")
    if pydevd is None:
        return
    deadline = time.monotonic() + timeout
    while pydevd.get_global_debugger() is not None:
        if time.monotonic() > deadline:
            raise RuntimeError("the last debug session's debugger has not ended")
        time.sleep(0.02)


def connect(port, name):
    """On a debugged job's worker, before its script: make the thread the program under debug,
    forget what was noted for the last job, wait for the last job's debugger to go, connect to
    the adapter listening on port and wait until the plugin has sent the breakpoints."""
    import debugpy  # noqa: T100

    include(threading.current_thread(), name)
    _noted.clear()
    wait_until_disposed()
    debugpy.connect(("127.0.0.1", int(port)))
    debugpy.wait_for_client()  # noqa: T100


def active():
    """Whether the plugin's debugger is attached to this interpreter."""
    debugpy = sys.modules.get("debugpy")
    return debugpy is not None and debugpy.is_client_connected()


def breakpoint_lines(function, breakpoints):
    """The lines of function's own code (not of functions nested in it) that breakpoints, a map
    of file to lines, name."""
    code = getattr(function, "__code__", None)
    if code is None:
        return []
    lines = {line for _, _, line in code.co_lines() if line}
    return sorted(lines & set(breakpoints.get(code.co_filename, [])))


def note_gui_callback(function):
    """Say, once per job and function, that breakpoints inside function do not pause: it runs on
    the GUI thread. The note goes to the run's console channel and to Output at the first one."""
    if not active():
        return
    from . import _host

    lines = breakpoint_lines(function, _host.call("Debug.breakpoints"))
    code = function.__code__
    if not lines or (code.co_filename, code.co_firstlineno) in _noted:
        return
    _noted.add((code.co_filename, code.co_firstlineno))
    where = ", ".join(f"line {line}" for line in lines)
    text = (f"Breakpoints in {code.co_name}() ({where} of {os.path.basename(code.co_filename)}) "
            "do not pause: it runs on the GUI thread, which the debugger cannot hold.")
    print(text)
    _host.call("Output.location", level="warning", text=text, path=code.co_filename,
               line=lines[0])
