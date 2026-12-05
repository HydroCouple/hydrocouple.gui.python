# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Run interactively: prints a line and writes into its run's outputs folder."""
from swmmvis import app, current_run

print("interactive: hello from", app.active_instance().title)
(current_run().outputs / "interactive.txt").write_text(current_run().mode, encoding="utf-8")
