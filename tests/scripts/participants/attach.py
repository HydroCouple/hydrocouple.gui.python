# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Attach a test participant to the active model (package 2k mode B, in-app tests).

Run interactively, on the GUI thread: ``attach.py <kind> <results.json> [interval]``. The
participant records what it saw in ``results.json``, from the run's thread.

Kinds:
- ``forcing``: adds 0.1 m3/s at J1 before every step and reads the ledger in finish();
- ``reader``: the same reads without the inflow (the baseline);
- ``raising``: raises ValueError at the third after_step();
- ``gui-call``: calls the application from before_step() and records the refusal;
- ``slow``: sleeps 2 ms per step and records its calls after each call (for a detach mid-run);
- ``idle``: does nothing (the overhead case).
"""
import json
import sys
import time
from pathlib import Path

from openswmm.engine import ForcingMode, RoutingTotal
from swmmvis import app, participants

CUBIC_FOOT = 0.028316846592  # m3; the engine's forcing and ledger use internal ft3 and ft3/s
FLOW = 0.1  # m3/s

kind, results = sys.argv[1], Path(sys.argv[2])
interval = float(sys.argv[3]) if len(sys.argv) > 3 else 0.0


class Participant:
    """Counts its calls and does what its kind says."""

    def __init__(self):
        self.seen = {"kind": kind, "prepare": 0, "before": 0, "after": 0, "finish": 0}

    def save(self):
        results.write_text(json.dumps(self.seen, indent=1), encoding="utf-8")

    def prepare(self, run):
        self.seen["prepare"] += 1
        self.seen["operation"] = run.operation
        self.seen["borrowed"] = run.solver.handle != 0
        return True

    def before_step(self, run):
        self.seen["before"] += 1
        if kind == "forcing":
            run.solver.forcing.node_lat_inflow("J1", FLOW / CUBIC_FOOT, mode=ForcingMode.ADD)
        elif kind == "gui-call" and self.seen["before"] == 1:
            try:
                app.active_instance()
                self.seen["guiCallRefusal"] = ""
            except Exception as error:  # noqa: BLE001 - the refusal is the result
                self.seen["guiCallRefusal"] = f"{type(error).__name__}: {error}"
        elif kind == "slow":
            time.sleep(0.002)
            self.save()

    def after_step(self, run):
        self.seen["after"] += 1
        if kind == "raising" and self.seen["after"] == 3:
            raise ValueError("participant failed on purpose")
        if kind == "slow":
            self.save()

    def finish(self, run, outcome):
        self.seen["finish"] += 1
        self.seen["outcome"] = outcome
        self.seen["seconds"] = run.seconds
        if kind in ("forcing", "reader"):
            ledger = run.solver.mass_balance.routing_total(RoutingTotal.FORCING_INFLOW)
            self.seen["forcedM3"] = ledger * CUBIC_FOOT
            receipt = run.solver.nodes["O1"].outfall.export_receipt
            self.seen["exportedM3"] = receipt["exported_m3"] - receipt["reversed_m3"]
        self.save()


attachment = participants.attach(Participant(), interval=interval)
print(f"Attached the {kind} participant to {attachment.model}.")
