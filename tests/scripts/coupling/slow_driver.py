# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""A coupling driver for the in-app scenario ``coupling``: exchange windows with a pause and no
engine, so a run can be canceled while it runs."""
import time

from swmmvis import coupling

config = coupling.config()
for _start, _end in coupling.windows(3600):
    time.sleep(float(config.parameters.get("pause_seconds", 0.5)))
