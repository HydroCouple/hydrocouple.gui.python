# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Prints one line, then fails at a known line so that its traceback is located in Output.

graphlib has no bytecode in the runtime; importing it must not write any there.
"""
import graphlib
import os

from swmmvis import current_run

print("console:", current_run().mode)
print("graphlib bytecode:", os.path.exists(graphlib.__cached__))


def fail():
    raise ValueError("console: failing on purpose")


fail()
