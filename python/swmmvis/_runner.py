# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Runs a script file in process for the plugin; its printed output goes to Output and the run's
``stdout.log``."""
import io
import runpy
import sys
import traceback
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

import _swmmvis

from . import _run


class _Output(io.TextIOBase):
    """A text stream that sends whole lines to the plugin's Output."""

    def __init__(self, log=None):
        self._pending = ""
        self._log = log

    def writable(self):
        return True

    def write(self, text):
        lines = (self._pending + text).split("\n")
        self._pending = lines.pop()
        for line in lines:
            self._line(line)
        return len(text)

    def flush(self):
        if self._pending:
            self._line(self._pending)
            self._pending = ""
        if self._log:
            self._log.flush()

    def _line(self, line):
        _swmmvis.write(line)
        if self._log:
            self._log.write(line + "\n")


def run_file(path, folder=None, mode="interactive"):
    """Run path as ``__main__`` for the run recorded in folder.

    Its output and any traceback go to Output and ``<folder>/stdout.log``; errors then re-raise.
    """
    log = open(Path(folder) / "stdout.log", "a", encoding="utf-8") if folder else None
    output = _Output(log)
    if folder:
        _run.begin(_run.RunContext(folder, mode))
    argv = sys.argv
    sys.argv = [path]
    try:
        with redirect_stdout(output), redirect_stderr(output):
            runpy.run_path(path, run_name="__main__")
    except BaseException:
        output.write(traceback.format_exc())
        raise
    finally:
        sys.argv = argv
        _run.end()
        output.flush()
        if log:
            log.close()
