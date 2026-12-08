# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Writes sys.argv to its run's outputs/argv.json, for the modes scenario's argument check."""
import json
import sys

from swmmvis import current_run

(current_run().outputs / "argv.json").write_text(json.dumps({"argv": sys.argv}), encoding="utf-8")
