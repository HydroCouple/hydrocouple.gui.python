# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Tools the in-app scenario ``tools-run`` opens and runs from the Analysis Toolbox."""
import json
import os
import time

from swmmvis import params as p
from swmmvis import tool


@tool(id="every-type", title="Every parameter type", toolset=["Checks"], tags=["test"])
def every_type(ctx, session: p.Session(), nodes: p.Objects("node", multiple=True),
               link: p.Objects("link"), layer: p.Layer(), results: p.Results1D(),
               mesh_results: p.Results2D(), source: p.FileIn("CSV (*.csv)"),
               target: p.FileOut("CSV (*.csv)", "every.csv"), folder: p.FolderIn(),
               out_folder: p.FolderOut("every"),
               threshold: p.Float(0.5, 0.0, 10.0, unit="cms", label="Threshold",
                                  help="Flows above it count."),
               count: p.Integer(3, minimum=1), flag: p.Boolean(True), label: p.Text("peak"),
               mode: p.Choice(["max", "mean"], "mean"),
               period: p.DateTimeRange("2026-01-01T00:00", "2026-01-02T00:00"),
               series: p.TimeSeriesName("TS1")):
    """One field of each type; it records the values it gets."""
    values = {name: repr(value) for name, value in locals().items() if name != "ctx"}
    (ctx.outputs / "values.json").write_text(json.dumps(values, indent=1), encoding="utf-8")
    ctx.result_file("Values", "values.json")


@tool(id="summary", title="Peak summary", toolset=["Checks"], tags=["test"])
def summary(ctx, nodes: p.Objects("node", multiple=True), threshold: p.Float(0.5, unit="cms"),
            mode: p.Choice(["max", "mean"])):
    """Writes a table of the chosen nodes."""
    ctx.progress(0.5, "Summarizing")
    rows = "".join(f"{node},{threshold},{mode}\n" for node in nodes)
    (ctx.outputs / "summary.csv").write_text("node,threshold,mode\n" + rows, encoding="utf-8")
    ctx.result_value("Nodes", ", ".join(nodes))
    ctx.result_file("Summary table", "summary.csv")
    ctx.message("info", f"{type(threshold).__name__} threshold {threshold}")
    return len(nodes)


@tool(id="slow", title="Slow tool", toolset=["Checks"], tags=["test"])
def slow(ctx, seconds: p.Float(60.0)):
    """Publishes a file, then waits until canceled."""
    (ctx.outputs / "partial.txt").write_text("written before the cancel\n", encoding="utf-8")
    ctx.result_file("Partial", "partial.txt")
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        time.sleep(0.05)


@tool(id="isolated-double", title="Isolated double", toolset=["Checks"], tags=["test"],
      isolated=True)
def isolated_double(ctx, x: p.Float(2.5)):
    """Doubles x in its own process."""
    ctx.result_value("Doubled", str(2 * x))
    ctx.result_value("Mode", ctx.mode)
    ctx.result_value("Process", str(os.getpid()))


def positive(values):
    if values["n"] <= 0:
        return "n must be positive"
    return None


@tool(id="checked", title="Checked tool", toolset=["Checks"], tags=["test"], validate=positive)
def checked(ctx, n: p.Integer(0)):
    """Refused unless n is positive."""
    ctx.result_value("n", str(n))


@tool(id="raises", title="Raising tool", toolset=["Checks"], tags=["test"])
def raises(ctx):
    """Fails."""
    raise ValueError("boom from the tool")


@tool(id="add-layer", title="Layer tool", toolset=["Checks"], tags=["test"])
def add_layer(ctx):
    """Adds a one-point layer to the model's project."""
    points = {"type": "FeatureCollection",
              "features": [{"type": "Feature", "properties": {"name": "P1"},
                            "geometry": {"type": "Point", "coordinates": [0.0, 0.0]}}]}
    path = ctx.outputs / "points.geojson"
    path.write_text(json.dumps(points), encoding="utf-8")
    ctx.result_layer("Points", path)
