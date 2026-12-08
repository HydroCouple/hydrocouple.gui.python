# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The application, its open models, snapshots and runs.

Every call that reaches the live model or the GUI runs on SWMMVis's GUI thread.
``inst.solver(read=True)`` and ``inst.native_edit(label)`` lend the live model's engine to the
calling thread for the ``with`` block only: do not wait for runs, dialogs or other events inside the
block. From another thread (a job) they raise GuiThreadError; a job changes the model with
``inst.apply(label, fn)``, which runs ``fn`` on the GUI thread.
"""
import os
import time
from dataclasses import dataclass

from . import _debug
from ._guard import ReadOnlyView
from ._host import call, on_gui_thread, run_on_gui
from ._tools import Tools

_CATEGORIES = ("nodes", "links", "subcatchments", "gages")


@dataclass(frozen=True)
class Selection:
    """Names of the selected objects by kind, as the map, tables and property panels share them."""

    nodes: list
    links: list
    subcatchments: list
    gages: list


@dataclass(frozen=True)
class Artifacts:
    """Files one run writes; ``complete`` once the run has settled."""

    inp: str
    rpt: str
    out: str
    surface: str
    other: list
    complete: bool


class Instance:
    """One open model in SWMMVis."""

    def __init__(self, info):
        self.id = info["id"]
        self.title = info["title"]
        self.path = info["path"]

    def __repr__(self):
        return f"<swmmvis.Instance {self.title!r} {self.path!r}>"

    @property
    def selection(self):
        """The current selection."""
        return Selection(**call("Instance.selection", instance=self.id))

    def select(self, *, nodes=(), links=(), subcatchments=(), gages=()):
        """Replace the selection; an empty call clears it."""
        call("Instance.select", instance=self.id, nodes=list(nodes), links=list(links),
             subcatchments=list(subcatchments), gages=list(gages))

    def attributes(self, category, name):
        """The attributes identify and the property panels show for one object.

        ``category`` is ``node``, ``link``, ``subcatchment`` or ``gage``.
        """
        return call("Instance.attributes", instance=self.id, category=category, name=name)

    def solver(self, read=True):
        """Borrow the live engine for reading: ``with inst.solver(read=True) as s: ...``.

        The solver is guarded: members that may change the model raise ReadOnlyError.
        """
        if not read:
            raise ValueError("inst.solver(read=False) is not offered; change the model with "
                             "inst.native_edit(label), which is one undo step")
        return _Borrow(self, None)

    def native_edit(self, label):
        """Borrow the live engine for one undoable edit: ``with inst.native_edit(label) as s:``.

        A clean exit commits the edit as one undo step named ``label`` and refreshes the map,
        property panels and tables; an exception rolls it back.
        """
        return _Borrow(self, label)

    def apply(self, label, fn):
        """Call ``fn(solver)`` inside ``native_edit(label)`` on the GUI thread; return its result.

        Works from any thread: a job waits while the GUI thread applies the edit. ``fn`` should
        only change the model: the GUI waits for it. Under the debugger, breakpoints inside ``fn``
        do not pause (the GUI thread is never held); the run says so.
        """
        _debug.note_gui_callback(fn)

        def edit():
            with self.native_edit(label) as s:
                return fn(s)

        return run_on_gui(edit)

    def snapshot(self):
        """Write a reviewable copy of the model's input and return it as a Snapshot."""
        return Snapshot(call("Instance.snapshot", instance=self.id))

    def run(self, interactive=False, *, overwrite=False, label=None):
        """Run the live model as Run in the ribbon does; it shows in Simulation Status.

        The model is saved first when it has changes. ``interactive=False`` shows no dialog and
        refuses the run instead; ``overwrite=True`` allows replacing existing results.
        """
        info = call("Instance.run", instance=self.id, interactive=bool(interactive),
                    overwrite=bool(overwrite), label=label or "")
        return Run(info["operation"])


class _Borrow:
    """The ``with`` block of inst.solver() (label None) or inst.native_edit(label)."""

    def __init__(self, instance, label):
        self._instance = instance
        self._label = label
        self._scope = None
        self._solver = None

    def __enter__(self):
        from openswmm.engine import Solver

        if self._label is None:
            info = call("Instance.solver", instance=self._instance.id)
        else:
            info = call("Instance.native_edit", instance=self._instance.id, label=self._label)
        self._scope = info["scope"]
        try:
            self._solver = Solver.from_handle(int(info["engine"]))
        except BaseException:
            call("Scope.end", scope=self._scope, commit=False)
            raise
        return self._solver if self._label is not None else ReadOnlyView(self._solver)

    def __exit__(self, kind, value, traceback):
        # Let go of the engine first: views of it go stale, then the lease or edit ends.
        try:
            self._solver.close()
        finally:
            call("Scope.end", scope=self._scope, commit=kind is None)
        return False


class Snapshot:
    """A reviewable input file written from the live model."""

    def __init__(self, path):
        self.path = path

    def __repr__(self):
        return f"<swmmvis.Snapshot {self.path!r}>"

    def solver(self):
        """An ordinary private Solver of the snapshot; report and output go beside it."""
        from openswmm.engine import Solver

        stem = os.path.splitext(self.path)[0]
        return Solver(self.path, stem + ".rpt", stem + ".out")


class Run:
    """One run started by SWMMVis."""

    def __init__(self, operation):
        self.id = operation

    def __repr__(self):
        return f"<swmmvis.Run {self.id} {self.phase}>"

    @property
    def phase(self):
        """``queued``, ``running``, ``succeeded``, ``failed`` or ``cancelled``."""
        return call("Run.status", operation=self.id)["phase"]

    @property
    def error(self):
        """The run's error text; empty unless it failed."""
        return call("Run.status", operation=self.id)["error"]

    def wait(self, timeout=None):
        """Wait until the run settles and return its phase; the application stays responsive.

        Raises TimeoutError after ``timeout`` seconds.
        """
        started = time.monotonic()
        if on_gui_thread():
            phase = call("Run.wait", operation=self.id,
                         timeout=-1 if timeout is None else float(timeout))["phase"]
        else:  # a job: the GUI thread keeps running, so poll
            while True:
                phase = self.phase
                if phase not in ("queued", "running"):
                    break
                if timeout is not None and time.monotonic() - started >= timeout:
                    break
                time.sleep(0.1)
        if phase in ("queued", "running"):
            raise TimeoutError(f"Run {self.id} is still {phase} after "
                               f"{time.monotonic() - started:.1f} s")
        return phase

    @property
    def artifacts(self):
        """The files the run writes."""
        return Artifacts(**call("Run.artifacts", operation=self.id))

    def results(self):
        """Open the run's results: ``openswmm.engine.Results`` of its output files."""
        from openswmm.engine import Results

        files = self.artifacts
        return Results.open(files.out, surface=files.surface or None)


class Plots:
    """The application's plot panels."""

    def variables(self, instance, category):
        """Variables of the active results for ``node``, ``link``, ``subcatchment`` or ``system``:
        dictionaries with ``key``, ``label`` and ``units``."""
        return call("Plots.variables", instance=instance.id, category=category)

    def time_series(self, instance, category, name, variable):
        """Add one result series to the time-series plot panel.

        ``variable`` is a key or a label from variables(), in any case; a label's trailing
        qualifier may be left out when that leaves one match (``"depth"`` for ``"Depth (node)"``).
        """
        known = self.variables(instance, category)
        wanted = variable.lower()
        key = next((v["key"] for v in known if v["key"] == variable), None)
        if key is None:
            key = next((v["key"] for v in known if v["label"].lower() == wanted), None)
        if key is None:
            short = [v["key"] for v in known if v["label"].lower().split(" (")[0] == wanted]
            key = short[0] if len(short) == 1 else None
        if key is None:
            labels = ", ".join(v["label"] for v in known) or "none: no results are active"
            raise ValueError(f"{category} results have no variable {variable!r}; they have "
                             f"{labels}")
        call("Plots.time_series", instance=instance.id, category=category, name=name, key=key)


class App:
    """The running SWMMVis."""

    plots = Plots()
    tools = Tools()

    def instances(self):
        """Every open model."""
        return [Instance(info) for info in call("App.instances")]

    def active_instance(self):
        """The model in the active window, or None."""
        info = call("App.active_instance")
        return Instance(info) if info else None
