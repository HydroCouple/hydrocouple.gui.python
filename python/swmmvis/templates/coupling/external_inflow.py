# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""External inflow from a Python model: a linear reservoir feeds a node of the model.

SWMMVis Automation coupling template. Role ``model``: the SWMM model that receives the water.
Parameters: ``node`` (where the water enters), ``rain_m3_s`` and ``rain_seconds`` (the inflow to
the reservoir and how long it lasts) and ``k_seconds`` (the reservoir's time constant: outflow is
storage / k).

In each exchange window the reservoir is integrated in small substeps, and its mean outflow over
the window is added to the node's lateral inflow for that window (``forcing.node_lat_inflow`` with
``ForcingMode.ADD``). The run writes ``outputs/inflow.csv`` and publishes the volume handed over.
Replace ``reservoir_outflow`` with your own model.
"""
import csv

from openswmm.engine import ForcingMode
from swmmvis import coupling, current_run

config = coupling.config()
run = current_run()
node = str(config.parameters["node"])
rain = float(config.parameters.get("rain_m3_s", 1.0))
rain_seconds = float(config.parameters.get("rain_seconds", 1800))
k = float(config.parameters.get("k_seconds", 900))


def reservoir_outflow(storage, start, end, substeps=60):
    """Integrate dS/dt = rain(t) - S/k over the window; return (mean outflow, end storage)."""
    dt = (end - start) / substeps
    released = 0.0
    for i in range(substeps):
        t = start + i * dt
        inflow = rain if t < rain_seconds else 0.0
        outflow = storage / k
        storage += (inflow - outflow) * dt
        released += outflow * dt
    return released / (end - start), storage


model = coupling.solver("model")
model.open()
model.initialize()
model.start()
rows = []
try:
    until = (model.end_datetime - model.start_datetime).total_seconds()
    storage = 0.0
    for start, end in coupling.windows(until):
        flow, storage = reservoir_outflow(storage, start, end)
        model.forcing.node_lat_inflow(node, flow, mode=ForcingMode.ADD, persist=True)
        model.advance_to(end)
        rows.append((start, end, flow, flow * (end - start), storage))
    model.forcing.node_lat_inflow(node, 0.0, mode=ForcingMode.ADD, persist=True)
    model.end()
finally:
    model.close()

with open(run.outputs / "inflow.csv", "w", newline="", encoding="utf-8") as file:
    writer = csv.writer(file)
    writer.writerow(["start_seconds", "end_seconds", "flow_m3_s", "volume_m3", "storage_m3"])
    writer.writerows(rows)
run.result_value("Inflow volume m³", f"{sum(r[3] for r in rows):.6f}")
run.result_value("Reservoir storage left m³", f"{rows[-1][4]:.6f}")
run.result_file("Inflow", "inflow.csv")
