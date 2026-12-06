# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""An extension whose setup fails (package 2d tests): it is reported, and the others load."""
from swmmvis import ui


class Broken(ui.Extension):
    title = "Broken extension"

    def setup(self, ctx):
        raise RuntimeError("broken on purpose")
