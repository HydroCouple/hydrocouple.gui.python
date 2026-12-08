# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Driver of a participant run configuration that raises (package 2k mode B, in-app dock test).

Its participant raises ValueError at its third after_step(), which fails the run.
"""


class Raising:
    def __init__(self):
        self.after = 0

    def after_step(self, run):
        self.after += 1
        if self.after == 3:
            raise ValueError("participant failed on purpose")


def participant(config):
    return Raising()
