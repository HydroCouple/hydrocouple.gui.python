# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The scripting plan's section 4 example, run interactively on tests/data/weir_model.inp.

The test driver selects weir W1, then runs a copy of this file in its run folder; the file writes
what it saw to section4.json beside itself. One change from the plan's sketch: the bindings keep a
weir's crest height on its weir view, ``link.weir.crest_height``, not on the link.
"""
import json
from pathlib import Path

from swmmvis import app

record = {}
inst = app.active_instance()

with inst.solver(read=True) as s:  # read lease + Solver.from_handle; GUI thread
    crest = s.links["W1"].weir.crest_height
record["crest_before"] = crest
record["selected_links"] = inst.selection.links

with inst.native_edit("Raise weir crests") as s:  # write lease, snapshot undo; GUI thread
    for name in inst.selection.links:
        s.links[name].weir.crest_height = 1.2

with inst.solver(read=True) as s:
    record["crest_after"] = s.links["W1"].weir.crest_height

snap = inst.snapshot()  # reviewable .inp; safe from any mode
with snap.solver() as s:  # an ordinary private Solver
    record["snapshot_crest"] = s.links["W1"].weir.crest_height
    record["snapshot_steps"] = sum(1 for _ in s.steps())
record["snapshot"] = snap.path

run = inst.run(interactive=False)  # IModelRuns (R2); shows in Simulation Status
record["run_phase"] = run.wait()
res = run.results()  # openswmm.engine.Results.open(run.artifacts.out)
record["run_output"] = run.artifacts.out
record["result_periods"] = len(res.nodes["J1"].depth.times)
res.close()
app.plots.time_series(inst, "node", "J1", "depth")
record["plotted"] = True

Path(__file__).with_name("section4.json").write_text(json.dumps(record, indent=2), encoding="utf-8")
