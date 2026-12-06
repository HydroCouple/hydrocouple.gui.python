# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Entry point of an isolated run: ``python3 -I -u -m swmmvis._isolated <run folder>``.

Reads ``run.json`` from the run folder, loads the application's engine library so that
``openswmm.engine`` uses it, and runs the script (or a coupling run's driver) as ``__main__``, or
calls the tool the record names with its parameters. SWMMVis reads what it prints, and a tool's results as JSON lines. A
traceback is printed, then sent to SWMMVis with its location in the script, and the run exits 1.
"""
import ctypes
import json
import sys
from pathlib import Path

from . import _imports, _run, _tools
from ._console import format_error, location
from ._errors import ToolInputError


def main(folder):
    record = json.loads((Path(folder) / "run.json").read_text(encoding="utf-8"))
    engine = record.get("engineImage")
    if engine:
        ctypes.CDLL(engine, mode=ctypes.RTLD_GLOBAL)
    tool = record.get("tool")
    script = tool["file"] if tool else record["script"]["path"]
    sys.argv = [script, *record.get("arguments", [])]
    coupling = record.get("coupling")
    if tool or coupling:  # results go to the run's History entry
        context = _tools.ToolContext(folder, "isolated", record.get("snapshot"),
                                     tool["id"] if tool else coupling["tool"])
    else:
        context = _run.RunContext(folder, "isolated", record.get("snapshot"))
    _run.begin(context)
    try:
        workspace = _imports.recorded_workspace(folder)
        if tool:
            with _imports.tool_imports(tool, workspace) as module:
                function = _tools.load(script, tool["function"], module)
                _tools.call_tool(function, tool.get("parameters", {}), context)
        else:
            _imports.run(script, workspace)
    except SystemExit:
        raise
    # Every other failure, KeyboardInterrupt included, is reported as the run's error.
    except BaseException as error:  # noqa: BLE001
        text = f"{error}\n" if isinstance(error, ToolInputError) else format_error(error, script)
        sys.stderr.write(text)
        sys.stderr.flush()
        where, line = location(error, script)
        print("@@swmmvis " + json.dumps({"traceback": text.rstrip("\n"), "path": where,
                                         "line": line}), file=sys.__stdout__, flush=True)
        sys.exit(1)
    finally:
        _run.end()


if __name__ == "__main__":
    main(sys.argv[1])
