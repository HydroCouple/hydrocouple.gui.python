# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""SWMMVis Automation: Python access to the running SWMMVis.

``app`` is the running application. For anything about a model or its results, swmmvis returns
``openswmm.engine`` objects::

    from swmmvis import app
    inst = app.active_instance()
    with inst.solver(read=True) as s:
        crest = s.links["W1"].weir.crest_height
"""
from . import params, participants
from ._errors import GuiThreadError, HostError, ReadOnlyError, SwmmvisError
from ._model import App, Artifacts, Instance, Plots, Run, Selection, Snapshot
from ._run import RunContext, current_run
from ._tools import tool

app = App()

__all__ = ["app", "App", "Artifacts", "current_run", "GuiThreadError", "HostError", "Instance",
           "params", "participants", "Plots", "ReadOnlyError", "Run", "RunContext", "Selection",
           "Snapshot", "SwmmvisError", "tool"]
