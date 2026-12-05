# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The Python Console's REPL: one ``code.InteractiveConsole`` for the session, on the GUI thread."""
import code

from ._console import Channel, bound
from ._host import call

_console = None
_channel = Channel("repl")


def push(line):
    """Push one input line, printing to the ``repl`` channel; the prompt shows if more is needed."""
    global _console
    if _console is None:
        _console = code.InteractiveConsole({"__name__": "__console__", "__doc__": None})
    with bound(_channel):
        more = _console.push(line)
    call("Console.prompt", more=more)
