# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Runs a script file for the plugin, with its printed output going to Output."""
import io
import runpy
import traceback
from contextlib import redirect_stderr, redirect_stdout

import _swmmvis


class _Output(io.TextIOBase):
    """A text stream that sends whole lines to the plugin's Output."""

    def __init__(self):
        self._pending = ""

    def writable(self):
        return True

    def write(self, text):
        lines = (self._pending + text).split("\n")
        self._pending = lines.pop()
        for line in lines:
            _swmmvis.write(line)
        return len(text)

    def flush(self):
        if self._pending:
            _swmmvis.write(self._pending)
            self._pending = ""


def run_file(path):
    """Run path as ``__main__``; its output and any traceback go to Output, then errors re-raise."""
    output = _Output()
    try:
        with redirect_stdout(output), redirect_stderr(output):
            runpy.run_path(path, run_name="__main__")
    except BaseException:
        output.write(traceback.format_exc())
        raise
    finally:
        output.flush()
