# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The Python Console's REPL: one ``code.InteractiveConsole`` for the session, on the GUI thread."""
import code

from ._console import Channel, bound
from ._host import call

_console = None
_channel = Channel("repl")


def _session():
    global _console
    if _console is None:
        _console = code.InteractiveConsole({"__name__": "__console__", "__doc__": None})
    return _console


def namespace():
    """The console's names; an editor's cells and selections run in them, as the REPL's lines do."""
    return _session().locals


def push(line):
    """Push one input line, printing to the ``repl`` channel; the prompt shows if more is needed."""
    with bound(_channel):
        more = _session().push(line)
    call("Console.prompt", more=more)
