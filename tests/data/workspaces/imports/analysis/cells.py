# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""A cell run from the editor imports the module beside this file."""

# %%
import helper
from swmmvis import current_run

(current_run().outputs / "cell.txt").write_text(helper.VALUE, encoding="utf-8")
