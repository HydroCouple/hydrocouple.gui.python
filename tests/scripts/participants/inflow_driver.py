# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Driver of a participant run configuration (package 2k mode B, in-app dock test).

``participant(config)`` returns a participant that adds ``parameters["flow"]`` m3/s at
``parameters["node"]`` before every step, writes one line with run.log(), and records the run's
forced-inflow ledger in ``parameters["results"]`` from finish().
"""
import json
from pathlib import Path

from openswmm.engine import ForcingMode, RoutingTotal

CUBIC_FOOT = 0.028316846592  # m3; the engine's forcing and ledger use internal ft3 and ft3/s


class Inflow:
    def __init__(self, config):
        self.flow = float(config.parameters["flow"])
        self.node = config.parameters["node"]
        self.results = Path(config.parameters["results"])

    def prepare(self, run):
        run.log(f"Adding {self.flow} m3/s at {self.node}.")

    def before_step(self, run):
        run.solver.forcing.node_lat_inflow(self.node, self.flow / CUBIC_FOOT, mode=ForcingMode.ADD)

    def finish(self, run, outcome):
        forced = run.solver.mass_balance.routing_total(RoutingTotal.FORCING_INFLOW) * CUBIC_FOOT
        self.results.write_text(json.dumps({"seconds": run.seconds, "forcedM3": forced,
                                            "outcome": outcome}), encoding="utf-8")


def participant(config):
    return Inflow(config)
