# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Run isolated: print a line, then crash the Python process."""
import os
import sys

print("crash: about to abort")
sys.stdout.flush()
os.abort()
