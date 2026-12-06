# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The run a script belongs to: its record folder, outputs, snapshot and progress."""
import json
import sys
from pathlib import Path

from ._errors import SwmmvisError
from ._host import call


class RunContext:
    """The run of the script SWMMVis is running; ``swmmvis.current_run()`` returns it.

    ``folder`` is the run record (``run.json``, ``stdout.log``), ``outputs`` the folder for the
    script's own files, ``mode`` is ``interactive``, ``job`` or ``isolated``, and ``snapshot`` is
    the path of the model snapshot an isolated run works on (None otherwise).
    """

    def __init__(self, folder, mode, snapshot=None):
        self.folder = Path(folder)
        self.outputs = self.folder / "outputs"
        self.mode = mode
        self.snapshot = snapshot

    def __repr__(self):
        return f"<swmmvis.RunContext {self.mode} {str(self.folder)!r}>"

    def progress(self, fraction, text=""):
        """Report progress, a fraction from 0 to 1, to Simulation Status and the run record."""
        fraction = min(max(float(fraction), 0.0), 1.0)
        if self.mode == "isolated":
            # The parent reads these lines from the child's output; they do not reach stdout.log.
            print("@@swmmvis " + json.dumps({"progress": fraction, "text": str(text)}),
                  file=sys.__stdout__, flush=True)
        else:
            call("Run.progress", fraction=fraction, text=str(text))


_current = None


def begin(context):
    """Make ``context`` the current run."""
    global _current
    _current = context


def end():
    """Clear the current run."""
    global _current
    _current = None


def active():
    """The current run, or None."""
    return _current


def current_run():
    """The run of the script SWMMVis is running."""
    if _current is None:
        raise SwmmvisError("No run is active: current_run() works in a script SWMMVis runs with "
                           "Run Script, Run Interactive or Run Isolated")
    return _current
