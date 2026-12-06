# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Runs a script file, or a cell of one, in process for the plugin."""
import runpy
import sys
import textwrap
from pathlib import Path

from . import _repl, _run
from ._console import Channel, bound, format_error, location
from ._host import call


def _recorded(folder, mode, path, body):
    """Call body() for the run recorded in folder; path is the file its tracebacks are located in.

    Printed text goes to the run's Python Console channel, named after the folder, and to
    ``<folder>/stdout.log``. A traceback also goes to Output, located at the line of path it came
    from (not for Stop's KeyboardInterrupt); then the error re-raises.
    """
    folder = Path(folder)
    with open(folder / "stdout.log", "a", encoding="utf-8") as log:
        channel = Channel(folder.name, log)
        _run.begin(_run.RunContext(folder, mode))
        try:
            with bound(channel, run=True):
                try:
                    body()
                except BaseException as error:
                    text = format_error(error, path)
                    channel.write(text)
                    if not isinstance(error, KeyboardInterrupt):
                        where, line = location(error, path)
                        call("Output.location", level="error", text=text.rstrip("\n"),
                             path=where, line=line)
                    raise
        finally:
            _run.end()


def run_file(path, folder, mode, arguments=()):
    """Run path as ``__main__`` with ``sys.argv[1:]`` = arguments, for the run recorded in folder."""
    def body():
        argv = sys.argv
        sys.argv = [path, *arguments]
        try:
            runpy.run_path(path, run_name="__main__")
        finally:
            sys.argv = argv
    _recorded(folder, mode, path, body)


def run_cell(origin, folder, first_line):
    """Run ``<folder>/cell.py``, the lines of origin from first_line on, in the Python Console's
    namespace on the GUI thread. Its tracebacks give origin's line numbers."""
    source = (Path(folder) / "cell.py").read_text(encoding="utf-8")

    def body():
        padded = "\n" * (first_line - 1) + textwrap.dedent(source)
        # Running the user's cell is the point.
        exec(compile(padded, origin, "exec"), _repl.namespace())  # noqa: S102
    _recorded(folder, "interactive", origin, body)
