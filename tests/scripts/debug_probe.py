# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""A script to debug: a function with locals of several kinds and a loop to step over."""
import sys


def compute(a, b):
    total = a + b
    items = {"a": a, "b": b, "names": ["x", "y"]}
    scale = 2
    return total * scale, items


def main():
    result, items = compute(3, 4)
    for i in range(3):
        result += i
    print("result", result, "items", sorted(items), "argv", sys.argv[1:])


if __name__ == "__main__":
    main()
