# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Python code that takes part in SWMMVis's own runs of a model (coupling mode B).

Attach a participant to the active model, on the GUI thread (a script run interactively, or the
Python Console). Every run of that model the user starts then calls it on the run's thread::

    from openswmm.engine import ForcingMode
    from swmmvis import participants

    class Inflow:
        def before_step(self, run):
            run.solver.forcing.node_lat_inflow("J1", 3.5, mode=ForcingMode.ADD)  # ft3/s

    attachment = participants.attach(Inflow(), interval=0)

A participant may define any of ``prepare(run)``, ``before_step(run)``, ``after_step(run)`` and
``finish(run, outcome)``:

- ``prepare`` is called once the engine is initialized; returning ``False`` or raising refuses the
  run;
- ``before_step`` and ``after_step`` come in pairs around the run's steps (every step, or no
  sooner than ``interval`` simulated seconds after the previous call);
- ``finish`` comes when the run ends, with ``"succeeded"``, ``"failed"`` or ``"cancelled"``.

``run.solver`` is the run's own engine, borrowed: read the model and use the engine's runtime
setters (``forcing``, ``coupling``) during a call, and keep nothing from it between calls. An
exception fails the run with its text. Inside a call, SWMMVis itself (``swmmvis.app``, plots,
dialogs) is out of reach, because the GUI thread may be waiting for the run: ``print()`` writes
to Output, ``run.log()`` to the run's History record (or Output), and anything else waits until
the run has ended. Keep calls short; the run waits for them.

The attachment lasts until ``detach()``, the model's close, or SWMMVis stopping the plugin.

A participant run configuration (``"kind": "participant"`` in ``swmmvis-workspace.json``) names a
driver that defines ``participant(config)``; the Workspace dock's **Attach** runs it and attaches
what it returns. Each run of the model then has a record in the Analysis Toolbox's History, with
the participant's ``run.log()`` lines.
"""
import json
import traceback
from dataclasses import dataclass, field

from . import _console, _imports
from ._errors import GuiThreadError, HostError
from ._host import call, on_gui_thread

try:
    import _swmmvis
except ImportError:  # outside SWMMVis
    _swmmvis = None


@dataclass(frozen=True)
class ParticipantConfig:
    """A participant run configuration, as its driver's ``participant(config)`` receives it."""

    name: str
    interval: float
    parameters: dict = field(default_factory=dict)
    workspace: str = ""


class ParticipantRun:
    """The run calling a participant. Valid only during the call."""

    def __init__(self, solver, operation, parameters, attachment=""):
        self.solver = solver  #: The run's engine, borrowed (openswmm.engine.Solver).
        self.operation = operation  #: The run's operation id (text).
        self.parameters = parameters  #: The attachment's parameters (dict).
        self.seconds = 0.0  #: Simulated seconds since the run's start.
        self.dt = 0.0  #: The step's length in seconds; 0 outside a step.
        self._attachment = attachment

    def log(self, text):
        """Write a line to the run's History record, or to Output when it has none."""
        _swmmvis.call("Participants.log", json.dumps(
            {"id": self._attachment, "operation": self.operation, "text": str(text)}))


class Attachment:
    """A participant attached to a model's runs."""

    def __init__(self, ident, model, participant):
        self.id = ident  #: Identity of the attachment.
        self.model = model  #: Name of the model it is attached to.
        self.participant = participant  #: The participant object.

    def detach(self):
        """Stop calling the participant. Waits for a call in progress; no call follows."""
        if _attachments.pop(self.id, None) is not None:
            call("Participants.detach", id=self.id)

    def __repr__(self):
        return f"<Attachment {self.id} to {self.model!r}>"


_attachments = {}


def attach(participant, *, interval=0.0, parameters=None):
    """Call ``participant`` in every run of the active model; return its :class:`Attachment`.

    :param participant: An object with any of ``prepare``, ``before_step``, ``after_step`` and
        ``finish``.
    :param interval: Simulated seconds between calls; 0 calls it at every step.
    :param parameters: Values passed to the participant as ``run.parameters``.
    :raises GuiThreadError: Off the GUI thread.
    :raises HostError: When SWMMVis refuses, for example for a model that runs in a separate
        process (the SWMM 5 engine or a component run).
    """
    if _swmmvis is None:
        raise HostError("participants need SWMMVis")
    if not on_gui_thread():
        raise GuiThreadError("attach() runs on the SWMMVis GUI thread only")
    adapter = _Adapter(participant, dict(parameters or {}))
    status, text = _swmmvis.attach_participant(adapter, float(interval))
    if status:
        raise HostError(text)
    reply = json.loads(text)["result"]
    attachment = Attachment(reply["id"], reply["model"], participant)
    adapter._id = attachment.id
    _attachments[attachment.id] = attachment
    return attachment


def _attach_configuration(driver, name, interval, parameters, tool, workspace):
    """Attach a participant run configuration; SWMMVis calls this on the GUI thread."""
    namespace = _imports.run(driver, workspace or None, run_name="__swmmvis_participant__")
    factory = namespace.get("participant")
    if not callable(factory):
        raise HostError(f"{driver} defines no participant(config) function")
    config = ParticipantConfig(name, float(interval), json.loads(parameters), workspace)
    attachment = attach(factory(config), interval=config.interval, parameters=config.parameters)
    call("Participants.configure", id=attachment.id, name=name, tool=tool)
    return attachment


def attachments():
    """The participants attached in this session."""
    return list(_attachments.values())


class _Output:
    """Sends a participant's printed text to Output."""

    @staticmethod
    def write(text):
        _swmmvis.write(text)
        return len(text)

    @staticmethod
    def flush():
        pass


class _Adapter:
    """What SWMMVis calls, with the GIL held, on the run's thread."""

    def __init__(self, participant, parameters):
        self._participant = participant
        self._parameters = parameters
        self._run = None
        self._id = ""

    def _call(self, method, engine, seconds, dt, operation, outcome):
        """Call the participant's method; return None, or why prepare refused the run."""
        with _console.bound(_Output()):
            try:
                return self._dispatch(method, engine, seconds, dt, operation, outcome)
            except BaseException:
                _swmmvis.write(traceback.format_exc())
                if method == "prepare":
                    self._close()
                raise

    def _dispatch(self, method, engine, seconds, dt, operation, outcome):
        if method == "prepare":
            from openswmm.engine import Solver

            self._run = ParticipantRun(Solver.from_handle(engine), operation, self._parameters,
                                       self._id)
            function = getattr(self._participant, "prepare", None)
            if function is not None and function(self._run) is False:
                self._close()
                return "prepare() returned False"
            return None
        run = self._run
        if run is None:
            return None
        run.seconds, run.dt = seconds, dt
        if method == "finish":
            try:
                function = getattr(self._participant, "finish", None)
                if function is not None:
                    function(run, outcome)
            finally:
                self._close()
            return None
        function = getattr(self._participant, method, None)
        if function is not None:
            function(run)
        return None

    def _close(self):
        """End the run's borrow on the run's thread."""
        run, self._run = self._run, None
        if run is not None:
            run.solver.close()

    def _release(self):
        """Drop the run objects; SWMMVis calls this after the attachment ended (any thread)."""
        self._run = None
