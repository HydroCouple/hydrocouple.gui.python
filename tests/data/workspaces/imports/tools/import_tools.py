# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""A tool that imports a module beside it, by name and relatively, and one at the root."""
import common
import tool_helper
from swmmvis import tool

from . import tool_helper as relative_helper


@tool(id="import-check", title="Import check", toolset=["Checks"], tags=["test"])
def import_check(ctx):
    """Publishes what its imports found."""
    ctx.result_value("Sibling", tool_helper.TEXT)
    ctx.result_value("Relative", relative_helper.TEXT)
    ctx.result_value("Root", common.NAME)
