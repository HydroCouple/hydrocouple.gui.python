# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Run isolated: read the snapshot SWMMVis handed over with an ordinary private Solver."""
import json

from openswmm.engine import Solver
from swmmvis import current_run

run = current_run()
run.progress(0.25, "opening the snapshot")
outputs = run.outputs
with Solver(run.snapshot, str(outputs / "snapshot.rpt"), str(outputs / "snapshot.out")) as s:
    crest = s.links["W1"].weir.crest_height
    steps = sum(1 for _ in s.steps())
run.progress(1.0, "done")
print(f"isolated: crest {crest}, {steps} steps")
(outputs / "isolated.json").write_text(json.dumps({"crest": crest, "steps": steps,
                                                   "mode": run.mode}), encoding="utf-8")
