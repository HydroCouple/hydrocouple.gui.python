# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Entry point of an isolated run: ``python3 -I -u -m swmmvis._isolated <run folder>``.

Reads ``run.json`` from the run folder, loads the application's engine library so that
``openswmm.engine`` uses it, and runs the script as ``__main__``. SWMMVis reads what it prints.
A traceback is printed, then sent to SWMMVis with its location in the script, and the run exits 1.
"""
import ctypes
import json
import runpy
import sys
from pathlib import Path

from . import _run
from ._console import format_error, location


def main(folder):
    record = json.loads((Path(folder) / "run.json").read_text(encoding="utf-8"))
    engine = record.get("engineImage")
    if engine:
        ctypes.CDLL(engine, mode=ctypes.RTLD_GLOBAL)
    script = record["script"]["path"]
    sys.argv = [script, *record.get("arguments", [])]
    _run.begin(_run.RunContext(folder, "isolated", record.get("snapshot")))
    try:
        runpy.run_path(script, run_name="__main__")
    except SystemExit:
        raise
    except BaseException as error:
        text = format_error(error, script)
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
