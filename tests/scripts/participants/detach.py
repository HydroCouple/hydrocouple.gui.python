# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Detach every participant, timing it (package 2k mode B, in-app tests).

Run interactively, on the GUI thread: ``detach.py [results.json]``. With a path, it records how
long each detach took and the participant's calls right after it.
"""
import json
import sys
import time
from pathlib import Path

from swmmvis import participants

record = []
for attachment in participants.attachments():
    start = time.monotonic()
    attachment.detach()
    seen = dict(getattr(attachment.participant, "seen", {}))
    record.append({"seconds": time.monotonic() - start,
                   "callsAfterDetach": seen.get("before", 0) + seen.get("after", 0)})
if len(sys.argv) > 1:
    Path(sys.argv[1]).write_text(json.dumps(record, indent=1), encoding="utf-8")
print(f"Detached {len(record)} participant(s).")
