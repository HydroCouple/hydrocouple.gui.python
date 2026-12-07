# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""A script to debug as a job: a function to pause in, a wait that Stop must cut short (arguments
``sleep <seconds>``) and an edit sent to the GUI thread (argument ``apply``)."""
import sys
import time

from swmmvis import app


def compute(a, b):
    total = a + b
    items = {"a": a, "b": b, "names": ["x", "y"]}
    scale = 2
    return total * scale, items


def edit(solver):
    touched = solver is not None
    return touched


def main():
    result, items = compute(3, 4)
    if "sleep" in sys.argv[1:]:
        time.sleep(float(sys.argv[sys.argv.index("sleep") + 1]))
    if "apply" in sys.argv[1:]:
        print("applied", app.active_instance().apply("debug probe", edit))
    print("result", result, "items", sorted(items))


if __name__ == "__main__":
    main()
