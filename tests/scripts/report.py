# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""A script the tools-compose scenario saves as a tool and runs from the Analysis Toolbox."""
from swmmvis import current_run

run = current_run()
(run.outputs / "report.txt").write_text(f"report from {run.mode}\n", encoding="utf-8")
print("report written")
