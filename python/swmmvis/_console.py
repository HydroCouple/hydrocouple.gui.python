# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Where printed text goes inside SWMMVis: the Python Console channel of the writing thread.

``sys.stdout`` and ``sys.stderr`` are replaced once by routers. A thread bound with
``bound(channel)`` writes to that channel; other threads write to the channel of the run in
progress, if there is one, and otherwise to the streams Python started with.
"""
import io
import os
import sys
import threading
import traceback
from contextlib import contextmanager

from ._host import call

_local = threading.local()
_run_channel = None  # the channel of the run in progress, for threads that are not bound


class Channel:
    """One Python Console channel; whole lines also go to an optional log file."""

    def __init__(self, name, log=None):
        self.name = name
        self._log = log
        self._pending = ""
        self._lock = threading.Lock()

    def write(self, text):
        with self._lock:
            lines = (self._pending + text).split("\n")
            self._pending = lines.pop()
        for line in lines:
            self._line(line)
        return len(text)

    def flush(self):
        with self._lock:
            pending, self._pending = self._pending, ""
        if pending:
            self._line(pending)
        if self._log:
            self._log.flush()

    def _line(self, line):
        call("Console.write", channel=self.name, text=line)
        if self._log:
            self._log.write(line + "\n")


class _Router(io.TextIOBase):
    """``sys.stdout`` or ``sys.stderr``: writes go to the writing thread's channel."""

    def __init__(self, fallback):
        self._fallback = fallback

    @property
    def encoding(self):
        return "utf-8"

    def writable(self):
        return True

    def _target(self):
        return getattr(_local, "channel", None) or _run_channel or self._fallback

    def write(self, text):
        target = self._target()
        return target.write(text) if target is not None else len(text)

    def flush(self):
        target = self._target()
        if target is not None:
            target.flush()


@contextmanager
def bound(channel, run=False):
    """Send this thread's printed text to ``channel``; with ``run``, also that of unbound threads."""
    global _run_channel
    if not isinstance(sys.stdout, _Router):
        sys.stdout = _Router(sys.stdout)
        sys.stderr = _Router(sys.stderr)
    previous = getattr(_local, "channel", None)
    _local.channel = channel
    if run:
        _run_channel = channel
    try:
        yield channel
    finally:
        channel.flush()
        _local.channel = previous
        if run:
            _run_channel = None


def _in(frame_file, script):
    # Resolved: a script run as a package's module has its resolved path in its frames.
    return os.path.normcase(os.path.realpath(frame_file)) == os.path.normcase(
        os.path.realpath(script))


def format_error(error, script):
    """The traceback of ``error`` from the first frame in ``script`` on, as ``python script`` shows
    it; the whole traceback if no frame is in the script. A relative import outside a package
    gets a hint."""
    tb = error.__traceback__
    while tb is not None and not _in(tb.tb_frame.f_code.co_filename, script):
        tb = tb.tb_next
    text = "".join(traceback.format_exception(type(error), error, tb or error.__traceback__))
    if isinstance(error, ImportError) and "no known parent package" in str(error):
        text += (f"Hint: {os.path.basename(script)} is not in a package, so it cannot use "
                 "relative imports (from . import ...). Import the modules beside it by name "
                 "(import helper), or put an __init__.py file in its folder to make the folder "
                 "a package.\n")
    return text


def location(error, script):
    """The line of ``script`` that ``error`` came from, as ``(path, line)``; ``("", 0)`` if none."""
    if isinstance(error, SyntaxError) and error.filename and error.lineno:
        return error.filename, error.lineno
    for frame in reversed(traceback.extract_tb(error.__traceback__)):
        if _in(frame.filename, script):
            return script, frame.lineno
    return "", 0
