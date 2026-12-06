# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Run as a job: where Python runs, a package only the environment has, and a process pool.

A spawned worker imports this file again as ``__mp_main__``, so the work is under the guard.
"""
import json
import multiprocessing
import sys

import demo_pkg
from swmmvis import current_run

if __name__ == "__main__":
    with multiprocessing.get_context("spawn").Pool(2) as pool:
        values = pool.map(abs, [-1, -2])
    record = {"prefix": sys.prefix, "executable": sys.executable,
              "demo_pkg": demo_pkg.__version__, "pool": values}
    print("env_probe:", record)
    (current_run().outputs / "env.json").write_text(json.dumps(record), encoding="utf-8")
