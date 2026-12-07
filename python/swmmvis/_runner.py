# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Runs a script file, a cell of one, or a tool, in process for the plugin.

Each run imports from the script's folder and its workspace (see ``_imports``).
"""
import json
import sys
import textwrap
from pathlib import Path

from . import _debug, _imports, _repl, _run, _tools
from ._console import Channel, bound, format_error, location
from ._errors import ToolInputError
from ._host import call


def _recorded(folder, mode, path, body, context=None):
    """Call body() for the run recorded in folder; path is the file its tracebacks are located in.

    Printed text goes to the run's Python Console channel, named after the folder, and to
    ``<folder>/stdout.log``. A traceback also goes to Output, located at the line of path it came
    from (not for Stop's KeyboardInterrupt, and a refused tool input is said without one); then
    the error re-raises. context is the run's RunContext (a new one by default).
    """
    folder = Path(folder)
    with open(folder / "stdout.log", "a", encoding="utf-8") as log:
        channel = Channel(folder.name, log)
        _run.begin(context or _run.RunContext(folder, mode))
        try:
            with bound(channel, run=True):
                try:
                    body()
                except ToolInputError as error:
                    channel.write(f"{error}\n")
                    raise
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


def run_file(path, folder, mode, arguments=(), debug=0):
    """Run path as ``__main__`` with ``sys.argv[1:]`` = arguments, for the run recorded in folder.

    debug is the port of the plugin's debug adapter: a job's worker first connects this
    interpreter to it and waits for the breakpoints (``_debug.connect``).
    """
    workspace = _imports.recorded_workspace(folder)

    def body():
        if debug:
            _debug.connect(debug, "Job")
        argv = sys.argv
        sys.argv = [path, *arguments]
        try:
            _imports.run(path, workspace)
        finally:
            sys.argv = argv
    _recorded(folder, mode, path, body)


def run_cell(origin, folder, first_line):
    """Run ``<folder>/cell.py``, the lines of origin from first_line on, in the Python Console's
    namespace on the GUI thread. Its tracebacks give origin's line numbers."""
    source = (Path(folder) / "cell.py").read_text(encoding="utf-8")
    workspace = _imports.recorded_workspace(folder)

    def body():
        padded = "\n" * (first_line - 1) + textwrap.dedent(source)
        with _imports.paths(origin, workspace):
            # Running the user's cell is the point.
            exec(compile(padded, origin, "exec"), _repl.namespace())  # noqa: S102
    _recorded(folder, "interactive", origin, body)


def run_tool(folder):
    """Run the tool that ``<folder>/run.json`` names with its parameters, as a job."""
    folder = Path(folder)
    record = json.loads((folder / "run.json").read_text(encoding="utf-8"))
    tool = record["tool"]
    context = _tools.ToolContext(folder, record["mode"], record.get("snapshot"), tool["id"])

    def body():
        with _imports.tool_imports(tool, _imports.recorded_workspace(folder)) as module:
            function = _tools.load(tool["file"], tool["function"], module)
            _tools.call_tool(function, tool.get("parameters", {}), context)
    _recorded(folder, record["mode"], tool["file"], body, context)


def run_coupling(folder):
    """Run the driver of the coupling run recorded in folder as ``__main__``, as a job; its
    current run is a ToolContext, so it publishes results as a tool does."""
    folder = Path(folder)
    record = json.loads((folder / "run.json").read_text(encoding="utf-8"))
    script = record["script"]["path"]
    context = _tools.ToolContext(folder, record["mode"], None, record["coupling"]["tool"])

    workspace = _imports.recorded_workspace(folder)

    def body():
        argv = sys.argv
        sys.argv = [script]
        try:
            _imports.run(script, workspace)
        finally:
            sys.argv = argv
    _recorded(folder, record["mode"], script, body, context)
