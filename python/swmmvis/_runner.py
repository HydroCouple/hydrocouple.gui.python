# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Runs a script file in process for the plugin."""
import runpy
import sys
from pathlib import Path

from . import _run
from ._console import Channel, bound, format_error, location
from ._host import call


def run_file(path, folder, mode, arguments=()):
    """Run path as ``__main__`` with ``sys.argv[1:]`` = arguments, for the run recorded in folder.

    Printed text goes to the run's Python Console channel, named after the folder, and to
    ``<folder>/stdout.log``. A traceback also goes to Output, located at the script line it came
    from (not for Stop's KeyboardInterrupt); then the error re-raises.
    """
    folder = Path(folder)
    with open(folder / "stdout.log", "a", encoding="utf-8") as log:
        channel = Channel(folder.name, log)
        _run.begin(_run.RunContext(folder, mode))
        argv = sys.argv
        sys.argv = [path, *arguments]
        try:
            with bound(channel, run=True):
                try:
                    runpy.run_path(path, run_name="__main__")
                except BaseException as error:
                    text = format_error(error, path)
                    channel.write(text)
                    if not isinstance(error, KeyboardInterrupt):
                        where, line = location(error, path)
                        call("Output.location", level="error", text=text.rstrip("\n"),
                             path=where, line=line)
                    raise
        finally:
            sys.argv = argv
            _run.end()
