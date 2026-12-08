# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Imports a module beside it and one at the workspace root, as `python main.py` would."""
import json
import sys

import common
import helper
from swmmvis import current_run

record = {"helper": helper.VALUE, "common": common.NAME, "name": __name__,
          "package": __package__, "path": sys.path[:4]}
print("imports:", record)
(current_run().outputs / "imports.json").write_text(json.dumps(record), encoding="utf-8")
