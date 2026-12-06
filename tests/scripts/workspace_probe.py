# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Run from a workspace: record where Python runs, the arguments and an optional package."""
import json
import sys

from swmmvis import current_run

try:
    import demo_pkg
    demo = demo_pkg.__version__
except ImportError:
    demo = None

if __name__ == "__main__":
    record = {"prefix": sys.prefix, "executable": sys.executable, "argv": sys.argv,
              "demo_pkg": demo}
    print("workspace_probe:", record)
    (current_run().outputs / "probe.json").write_text(json.dumps(record), encoding="utf-8")
