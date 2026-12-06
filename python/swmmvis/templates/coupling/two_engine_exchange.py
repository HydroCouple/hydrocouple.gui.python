# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Two engines in step: an upstream model's outfall flows onto a downstream 2D surface.

SWMMVis Automation coupling template (two-engine exchange). Roles:

- ``upstream``: a model whose outfall (parameter ``outfall``) gives the exchanged water;
- ``downstream``: a model with a 2D surface that accepts runtime sources (the CPU
  LOCAL_INERTIAL or DIFFUSIVE_WAVE surface solver); the water enters its cell ``cell``
  (parameter, default 0). It must run at least as long as the upstream model.

In each exchange window both engines advance to its end: first the upstream model, then the
downstream one, whose surface source over the window is the upstream outfall's net export over the
same window. Both engines document their receipts. The outfall's ``export_receipt`` counts water
that has left the upstream model; the source's ``source_receipt`` counts water requested, applied
and rejected into the downstream surface. The run writes ``outputs/receipts.json`` and fails unless
the downstream requested volume equals the upstream export, and requested equals applied plus
rejected, to 1e-9 relative.
"""
import json

from openswmm.engine import RuntimeSource
from swmmvis import coupling, current_run

SOURCE = "upstream-outfall"
TOLERANCE = 1e-9

config = coupling.config()
run = current_run()
outfall_name = str(config.parameters["outfall"])
cell = int(config.parameters.get("cell", 0))
upstream = coupling.solver("upstream")
downstream = coupling.solver("downstream")
for engine in (upstream, downstream):
    engine.open()
    engine.initialize()
    engine.start()
try:
    if not downstream.coupling.capabilities["surface_sources"]:
        raise RuntimeError("the downstream model's 2D surface does not accept runtime sources; "
                           "use the CPU LOCAL_INERTIAL or DIFFUSIVE_WAVE surface solver")
    outfall = upstream.nodes[outfall_name].outfall
    until = (upstream.end_datetime - upstream.start_datetime).total_seconds()
    exported_before = 0.0
    windows = []
    for start, end in coupling.windows(until):
        upstream.advance_to(end)
        receipt = outfall.export_receipt
        exported = receipt["exported_m3"] - receipt["reversed_m3"]
        volume = exported - exported_before
        exported_before = exported
        downstream.coupling.set_sources([
            RuntimeSource(SOURCE, "surface", cell, volume / (end - start), until_seconds=end)])
        downstream.advance_to(end)
        got = downstream.surface2d.source_receipt(SOURCE, cell)
        windows.append({"start_seconds": start, "end_seconds": end, "exported_m3": volume,
                        "requested_m3": got.requested_m3, "applied_m3": got.applied_m3,
                        "rejected_m3": got.rejected_m3})
    for engine in (upstream, downstream):
        engine.end()
finally:
    for engine in (upstream, downstream):
        engine.close()

last = windows[-1]
totals = {"exported_m3": sum(w["exported_m3"] for w in windows),
          "requested_m3": last["requested_m3"], "applied_m3": last["applied_m3"],
          "rejected_m3": last["rejected_m3"]}
limit = TOLERANCE * max(1.0, abs(totals["exported_m3"]))
totals["requested_minus_exported_m3"] = totals["requested_m3"] - totals["exported_m3"]
totals["requested_minus_applied_and_rejected_m3"] = (
    totals["requested_m3"] - totals["applied_m3"] - totals["rejected_m3"])
totals["tolerance_m3"] = limit
(run.outputs / "receipts.json").write_text(
    json.dumps({"outfall": outfall_name, "cell": cell, "windows": windows, "totals": totals},
               indent=1), encoding="utf-8")
for title, key in (("Exported m³", "exported_m3"), ("Requested m³", "requested_m3"),
                   ("Applied m³", "applied_m3"), ("Rejected m³", "rejected_m3")):
    run.result_value(title, f"{totals[key]:.6f}")
run.result_file("Receipts", "receipts.json")
if abs(totals["requested_minus_exported_m3"]) > limit:
    raise RuntimeError(f"the downstream requested {totals['requested_m3']} m³ but the upstream "
                       f"exported {totals['exported_m3']} m³")
if abs(totals["requested_minus_applied_and_rejected_m3"]) > limit:
    raise RuntimeError(f"requested {totals['requested_m3']} m³ is not applied "
                       f"{totals['applied_m3']} m³ plus rejected {totals['rejected_m3']} m³")
