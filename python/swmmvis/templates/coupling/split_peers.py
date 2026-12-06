# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""1D-2D split peers: the engine's native network and surface peers on one 2D model.

SWMMVis Automation coupling template. Role ``model``: a model with a 2D surface and nodes coupled
to it. Two engines run the same input: the network peer (1D, with the binary output) and the
surface peer (2D, without a 1D output). As the engine's guide describes (``native_peers.rst``),
the surface's geometry is applied to the network, and the network's callback has the surface
evaluate each exchange request; the network's steps drive both.

The peers' water receipts (``SplitFrame.source`` and ``outfall_return``) exist only when the
engine is built with its reviewed-source profile; this template does not need them and says so in
the run's messages. Progress follows the network's elapsed time.
"""
from datetime import timedelta

from openswmm.engine import Solver, SplitRole
from swmmvis import coupling, current_run

config = coupling.config()
run = current_run()
files = config.roles["model"]
network = Solver(files.inp, files.rpt, files.out)
surface = Solver(files.inp, files.rpt.with_name(files.rpt.stem + "-surface.rpt"), None)
calls = 0
try:
    network.open()
    surface.open()
    network.split.validate_input()
    network.split.configure(SplitRole.NETWORK)
    surface.split.configure(SplitRole.SURFACE)
    surface.initialize()
    geometry = surface.split.geometry()
    network.initialize()
    network.split.apply_geometry(geometry)

    def exchange(phase, request):
        global calls
        calls += 1
        return surface.split.evaluate(phase, request)

    network.split.set_callback(exchange)
    surface.start(False)
    network.start(True)
    total = (network.end_datetime - network.start_datetime).total_seconds()
    elapsed = network.step()
    while elapsed != timedelta(0):
        run.progress(min(elapsed.total_seconds() / total, 1.0),
                     f"Network at {elapsed.total_seconds():g} s")
        elapsed = network.step()
    network.end()
    geometry.close()
finally:
    network.destroy()
    surface.destroy()

run.message("info", "The peers' water receipts need the engine's reviewed-source profile; "
                    "this build does not provide them, so none are checked.")
run.result_value("Exchanges", str(calls))
