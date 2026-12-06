# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Two-domain 2D exchange: water and species enter a model's surface and groundwater.

SWMMVis Automation coupling template, after the engine's ``runtime_2d_coupling.py`` example. Role
``model``: a model whose 2D surface and saturated groundwater accept runtime sources (the CPU
surface solver and an active aquifer). Parameters: ``surface_cell``, ``groundwater_cell``,
``flow_m3_s`` (each source's total rate), ``species`` and ``concentration``.

In each exchange window both sources are set for the window, the model advances to its end, and
each source's cumulative receipt is read. The run writes ``outputs/receipts.json`` with the water
exchanged per window and the receipts, and stops with a clear message when the model lacks either
capability.
"""
import json
from dataclasses import asdict

from openswmm.engine import RuntimeSource
from swmmvis import coupling, current_run

config = coupling.config()
run = current_run()
surface_cell = int(config.parameters.get("surface_cell", 0))
groundwater_cell = int(config.parameters.get("groundwater_cell", 0))
flow = float(config.parameters.get("flow_m3_s", 0.001))
concentrations = {str(config.parameters.get("species", "TSS")):
                  float(config.parameters.get("concentration", 5))}

model = coupling.solver("model")
model.open()
model.initialize()
model.start()
windows = []
try:
    flags = model.coupling.capabilities
    if not flags["surface_sources"] or not flags["groundwater_sources"]:
        raise RuntimeError("this template needs a 2D surface that accepts runtime sources and an "
                           "active aquifer (the CPU surface solver and groundwater)")
    until = (model.end_datetime - model.start_datetime).total_seconds()
    previous = {"surface": 0.0, "groundwater": 0.0}
    for _start, end in coupling.windows(until):
        model.coupling.set_sources([
            RuntimeSource("provider", "surface", surface_cell, flow, concentrations,
                          until_seconds=end),
            RuntimeSource("provider", "groundwater", groundwater_cell, flow, concentrations,
                          until_seconds=end)])
        model.advance_to(end)
        receipts = {"surface": model.surface2d.source_receipt("provider", surface_cell),
                    "groundwater": model.groundwater2d.source_receipt("provider",
                                                                      groundwater_cell)}
        windows.append({"end_seconds": end,
                        "exchange_m3": {d: r.applied_m3 - previous[d] for d, r in receipts.items()},
                        "receipts": {d: asdict(r) for d, r in receipts.items()}})
        previous = {d: r.applied_m3 for d, r in receipts.items()}
    model.end()
finally:
    model.close()

(run.outputs / "receipts.json").write_text(json.dumps({"windows": windows}, indent=1),
                                           encoding="utf-8")
for domain in ("surface", "groundwater"):
    run.result_value(f"{domain.capitalize()} applied m³", f"{previous[domain]:.6f}")
run.result_file("Receipts", "receipts.json")
