# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Runs Python tools from a script with app.tools.run (in-app scenario tools-compose)."""
import json
import os

from swmmvis import app, current_run

BASE = "py.weir-model-scripts."
given = app.tools.run(BASE + "summary", nodes=["J1"], threshold=0.25, mode="mean")
defaulted = app.tools.run(BASE + "summary")
isolated = app.tools.run(BASE + "isolated-double", x=4.0)
listed = [entry["id"] for entry in app.tools.list()]
composed = {"given": given, "defaulted": defaulted, "isolated": isolated, "listed": listed,
            "pid": os.getpid()}
(current_run().outputs / "composed.json").write_text(json.dumps(composed, indent=1),
                                                     encoding="utf-8")
