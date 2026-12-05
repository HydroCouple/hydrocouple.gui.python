# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Runs until stopped: marks that it started, then loops in Python."""
from swmmvis import current_run

(current_run().outputs / "started").write_text("started\n", encoding="utf-8")
print("busy: started")
count = 0
while True:
    count += 1
