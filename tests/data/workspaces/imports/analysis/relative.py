# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""A relative import from a folder that is not a package: Python refuses it."""
from . import helper

print(helper.VALUE)
