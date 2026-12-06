# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Inflow in your own runs: a Python hydrograph added at a node before every step.

This is a run participant (``"kind": "participant"`` in ``swmmvis-workspace.json``). Attach it to
the open model from the Workspace dock; SWMMVis then calls it in every run of that model you
start. Before each step it adds the hydrograph's flow at ``parameters["node"]``; when the run ends
it logs the volume it added, which the run's History record shows. Detach it to stop.

Parameters:
- ``node``: the node that receives the inflow;
- ``flow_m3_s``: the peak flow in m3/s;
- ``rise_seconds``: the time to the peak; 0 for a constant flow.

``run.solver`` is the run's own engine, borrowed for the call. Keep the calls short (the run waits
for them), and use ``run.log()`` rather than SWMMVis's windows, which are out of reach during a run.
"""
from openswmm.engine import ForcingMode, RoutingTotal

CUBIC_FOOT = 0.028316846592  # m3: the engine's forcing and ledger use internal ft3/s and ft3


class InflowParticipant:
    """Adds the hydrograph at the node before every step."""

    def __init__(self, config):
        self.node = str(config.parameters.get("node", ""))
        self.flow = float(config.parameters.get("flow_m3_s", 0.1))
        self.rise = float(config.parameters.get("rise_seconds", 0))

    def flow_at(self, seconds):
        """The hydrograph in m3/s: a linear rise to the peak, then the peak."""
        if self.rise <= 0:
            return self.flow
        return self.flow * min(1.0, seconds / self.rise)

    def prepare(self, run):
        if not self.node:
            raise ValueError("set parameters.node in swmmvis-workspace.json to the node that "
                             "receives the inflow")
        run.solver.nodes[self.node]  # raises for a node the model does not have
        run.log(f"Adding up to {self.flow} m3/s at {self.node}.")

    def before_step(self, run):
        run.solver.forcing.node_lat_inflow(self.node, self.flow_at(run.seconds) / CUBIC_FOOT,
                                           mode=ForcingMode.ADD)

    def finish(self, run, outcome):
        forced = run.solver.mass_balance.routing_total(RoutingTotal.FORCING_INFLOW) * CUBIC_FOOT
        run.log(f"Forced inflow: {forced:.3f} m3 over {run.seconds:.0f} s ({outcome}).")


def participant(config):
    """SWMMVis calls this when you attach the configuration."""
    return InflowParticipant(config)
