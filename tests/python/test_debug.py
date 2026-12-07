# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Tests of swmmvis._debug: the in-process debugger's helpers, with no SWMMVis and no debugger.

Run with the base runtime: ``python3 -I -B test_debug.py --evidence <folder>``.
"""
import argparse
import datetime
import sys
import threading
import types
import unittest
from pathlib import Path

from swmmvis import _debug

ARGS = None


class DebugTest(unittest.TestCase):
    def test_an_excluded_thread_carries_pydevd_marks(self):
        # The marks pydevd puts on its own daemon threads, which it neither traces nor suspends.
        thread = threading.Thread(target=lambda: None)
        _debug.exclude(thread)
        self.assertTrue(thread.pydev_do_not_trace)
        self.assertTrue(thread.is_pydev_daemon_thread)

    def test_an_included_daemon_thread_keeps_the_session_alive(self):
        # SWMMVis's job workers are daemon threads to Python, and pydevd ends a session whose live
        # user threads are all daemons (CheckAliveThread, every 0.2 s), resuming what it paused.
        from debugpy._vendored import force_pydevd  # noqa: F401
        # isort: split
        import pydevd

        gate = threading.Event()
        worker = threading.Thread(target=gate.wait, daemon=True)
        worker.start()
        me = threading.current_thread()
        _debug.exclude(me)  # as the GUI thread is
        try:
            self.assertFalse(pydevd.PyDB.has_user_threads_alive(None))
            _debug.include(worker, "Job")
            self.assertEqual(worker.name, "Job")
            self.assertTrue(pydevd.PyDB.has_user_threads_alive(None))
        finally:
            gate.set()
            worker.join()
            del me.pydev_do_not_trace, me.is_pydev_daemon_thread

    def test_connecting_waits_for_the_last_debugger_to_go(self):
        # pydevd disposes itself on its own thread once its adapter closed the socket, after the
        # run ended; debugpy.connect while it still exists reuses it and never connects.
        answers = [object(), object(), None]
        stub = types.SimpleNamespace(get_global_debugger=lambda: answers.pop(0))
        real = sys.modules.get("pydevd")
        sys.modules["pydevd"] = stub
        try:
            _debug.wait_until_disposed(1.0)
            self.assertEqual(answers, [])
            stub.get_global_debugger = object
            with self.assertRaises(RuntimeError):
                _debug.wait_until_disposed(0.1)
            del sys.modules["pydevd"]
            _debug.wait_until_disposed(0.1)  # no pydevd yet: nothing to wait for
        finally:
            if real is not None:
                sys.modules["pydevd"] = real
            else:
                sys.modules.pop("pydevd", None)

    def test_breakpoint_lines_are_the_functions_own(self):
        def outer(x):
            y = x + 1

            def inner():
                return y * 2

            return inner()

        file = outer.__code__.co_filename
        first = outer.__code__.co_firstlineno
        breakpoints = {file: [first + 1, first + 4, first + 40], "/elsewhere.py": [first + 1]}
        self.assertEqual(_debug.breakpoint_lines(outer, breakpoints), [first + 1])
        self.assertEqual(_debug.breakpoint_lines(outer, {}), [])
        self.assertEqual(_debug.breakpoint_lines(42, breakpoints), [])

    def test_nothing_is_active_before_listening(self):
        self.assertFalse(_debug.active())
        _debug.note_gui_callback(lambda: None)  # no debugger, no host: nothing to say


def main():
    global ARGS
    parser = argparse.ArgumentParser()
    parser.add_argument("--evidence", required=True)
    ARGS, rest = parser.parse_known_args()
    stamp = datetime.datetime.now(datetime.UTC).strftime("%Y%m%dT%H%M%S.%fZ")
    ARGS.run = str(Path(ARGS.evidence) / "runs" / stamp)
    Path(ARGS.run).mkdir(parents=True)
    with open(Path(ARGS.run) / "unittest.log", "w", encoding="utf-8") as log:
        runner = unittest.TextTestRunner(stream=_Tee(log, sys.stderr), verbosity=2)
        result = unittest.main(argv=[sys.argv[0], *rest], testRunner=runner, exit=False).result
    print(f"Evidence: {ARGS.run}")
    sys.exit(0 if result.wasSuccessful() else 1)


class _Tee:
    """Writes to the run's log and to stderr."""

    def __init__(self, *streams):
        self.streams = streams

    def write(self, text):
        for stream in self.streams:
            stream.write(text)

    def flush(self):
        for stream in self.streams:
            stream.flush()


if __name__ == "__main__":
    main()
