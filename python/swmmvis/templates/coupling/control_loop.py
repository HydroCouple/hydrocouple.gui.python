# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""A real-time control loop: a link's setting follows a node's depth.

SWMMVis Automation coupling template. Role ``model``. Parameters: ``node`` (the sensor),
``link`` (the actuator: an orifice, weir or pump that takes a setting from 0 to 1),
``target_depth`` (m) and ``gain`` (setting per metre of error).

At the start of each exchange window the loop reads the node's depth and sets the link to
``0.5 + gain * (depth - target_depth)``, kept within 0 and 1, through ``forcing.link_setting``; the
model then advances to the window's end. The run writes ``outputs/control.csv`` and publishes the
last setting and the largest depth. Replace ``decide`` with your own controller.
"""
import csv

from swmmvis import coupling, current_run

config = coupling.config()
run = current_run()
node = str(config.parameters["node"])
link = str(config.parameters["link"])
target = float(config.parameters.get("target_depth", 0.5))
gain = float(config.parameters.get("gain", 1.0))


def decide(depth):
    """The link's setting for a depth."""
    return min(1.0, max(0.0, 0.5 + gain * (depth - target)))


model = coupling.solver("model")
model.open()
model.initialize()
model.start()
rows = []
try:
    until = (model.end_datetime - model.start_datetime).total_seconds()
    for _start, end in coupling.windows(until):
        depth = model.nodes[node].depth
        setting = decide(depth)
        model.forcing.link_setting(link, setting, persist=True)
        model.advance_to(end)
        rows.append((end, depth, setting))
    model.end()
finally:
    model.close()

with open(run.outputs / "control.csv", "w", newline="", encoding="utf-8") as file:
    writer = csv.writer(file)
    writer.writerow(["end_seconds", "depth_m", "setting"])
    writer.writerows(rows)
run.result_value("Last setting", f"{rows[-1][2]:.4f}")
run.result_value("Largest depth m", f"{max(r[1] for r in rows):.4f}")
run.result_file("Control", "control.csv")
