# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Helpers for coupling drivers: the run's models, exchange windows and progress.

A coupling run configuration (``"kind": "coupling"`` in ``swmmvis-workspace.json``) names models by
role. When it runs, SWMMVis puts each role's model in the run folder (a snapshot of an open model,
else a copy of its file), writes ``coupling.json`` and runs the driver as ``__main__``, with the run
as its current run::

    from swmmvis import coupling

    config = coupling.config()
    upstream = coupling.solver("upstream")
    ...
    for start, end in coupling.windows(until):
        ...

The driver uses the engine's own API (``advance_to``, ``coupling``, ``forcing``, ``split``); this
module only supplies the files, the windows and the progress.
"""
import json
import math
from dataclasses import dataclass
from pathlib import Path

from ._run import current_run


@dataclass(frozen=True)
class Role:
    """One model of the run: its input, report and output files in the run folder."""

    name: str
    inp: Path
    rpt: Path
    out: Path
    source: Path
    open: bool


@dataclass(frozen=True)
class Config:
    """The running configuration: its name, exchange interval (s), parameters and roles."""

    name: str
    interval: float
    parameters: dict
    roles: dict


def config():
    """The configuration of the coupling run in progress, from its ``coupling.json``."""
    data = json.loads((current_run().folder / "coupling.json").read_text(encoding="utf-8"))
    roles = {name: Role(name, Path(role["inp"]), Path(role["rpt"]), Path(role["out"]),
                        Path(role["source"]), bool(role["open"]))
             for name, role in data["roles"].items()}
    return Config(data["name"], float(data["interval"]), dict(data.get("parameters") or {}),
                  roles)


def solver(role):
    """An ordinary, unopened ``openswmm.engine.Solver`` on a role's files."""
    from openswmm.engine import Solver

    files = config().roles[role]
    return Solver(files.inp, files.rpt, files.out)


def windows(until, start=0.0, interval=None):
    """Yield the exchange windows ``(start, end)`` from start to until, in seconds, each the
    configuration's interval long (the last may be shorter), reporting the run's progress."""
    step = float(interval if interval is not None else config().interval)
    if step <= 0 or until <= start:
        raise ValueError(f"windows need a positive interval and until after start, not "
                         f"interval={step}, start={start}, until={until}")
    run = current_run()
    count = math.ceil((until - start) / step - 1e-9)
    begin = float(start)
    for k in range(1, count + 1):
        end = min(start + k * step, until)
        run.progress((k - 1) / count, f"Exchange {k} of {count}, to {end:g} s")
        yield begin, end
        begin = end
    run.progress(1.0, f"Exchanged {count} windows to {until:g} s")
