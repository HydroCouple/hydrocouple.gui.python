# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The ``tool`` decorator, and how SWMMVis loads and calls a tool with its context."""
import hashlib
import importlib.util
import inspect
import json
import sys
from pathlib import Path

from . import _run, params
from ._errors import SwmmvisError, ToolInputError
from ._host import call
from ._run import RunContext


def _default_title(name):
    return name.replace("_", " ").strip().capitalize()


def _first_paragraph(text):
    """The first paragraph of a docstring, on one line."""
    paragraph = []
    for line in (text or "").strip().splitlines():
        if not line.strip():
            break
        paragraph.append(line.strip())
    return " ".join(paragraph)


class ToolInfo:
    """What ``@tool`` declared about a function; stored as its ``__swmmvis_tool__``."""

    def __init__(self, function, id, title, description, toolset, tags, isolated, validate):
        self.function = function
        self.id = id
        self.title = title
        self.description = description
        self.toolset = toolset
        self.tags = tags
        self.isolated = isolated
        self.validate = validate

    def __repr__(self):
        return f"<swmmvis tool {self.id!r} {self.title!r}>"


def tool(function=None, *, id=None, title=None, description=None, toolset=(), tags=(),
         isolated=False, validate=None):
    """Make a function an Analysis Toolbox tool.

    ``id`` defaults to the function's name with ``-`` for ``_``, ``title`` to its name in words,
    ``description`` to its docstring's first paragraph and ``tags`` to ``["python"]``. ``toolset``
    is the folder (a string) or folders (a list) it appears in. ``isolated=True`` runs it in its own
    process. ``validate`` is a function given the values as a dict; a returned string refuses the
    run with that reason. SWMMVis reads these arguments without importing the file, so all but
    ``validate`` must be literals.

    The function's first parameter is the run's context; each other parameter is annotated with a
    :mod:`swmmvis.params` type. The function is returned unchanged and can still be called.
    """
    def mark(target):
        name = target.__name__
        target.__swmmvis_tool__ = ToolInfo(
            target,
            id if id is not None else name.replace("_", "-"),
            title if title is not None else _default_title(name),
            description if description is not None else _first_paragraph(target.__doc__),
            (toolset,) if isinstance(toolset, str) else tuple(toolset),
            tuple(tags) or ("python",),
            bool(isolated),
            validate)
        return target

    return mark(function) if function is not None else mark



class ToolContext(RunContext):
    """What a tool gets as its first argument: its run (folder, outputs, mode, progress) and the
    calls that publish its results to the run's History entry in the Analysis Toolbox.

    ``results`` lists what the tool published, as dicts with ``kind`` (``value``, ``file`` or
    ``layer``), ``title`` and ``value`` or ``path``.
    """

    def __init__(self, folder, mode, snapshot=None, tool_id=None, publish=True):
        super().__init__(folder, mode, snapshot)
        self.tool_id = tool_id
        self.results = []
        self._publish = publish

    def __repr__(self):
        return f"<swmmvis.ToolContext {self.tool_id} {self.mode} {str(self.folder)!r}>"

    @property
    def cancelled(self):
        """Whether the run was asked to stop. An in-process run also gets KeyboardInterrupt; an
        isolated one is ended, so this stays False there."""
        return self.mode != "isolated" and self._publish and bool(call("Run.cancelled"))

    def message(self, level, text):
        """Add a message (``info``, ``warning`` or ``error``) to the run's History entry; a
        warning makes it complete with warnings."""
        self._send({"kind": "message", "level": str(level), "text": str(text)})

    def result_value(self, title, value):
        """Publish a short value, such as ``"12.5 cms"``."""
        self._result({"kind": "value", "title": str(title), "value": str(value)})

    def result_file(self, title, path):
        """Publish a file the tool wrote; a relative path is in ``outputs``."""
        self._result({"kind": "file", "title": str(title), "path": self._existing(path)})

    def result_layer(self, title, path):
        """Add a vector or raster file as a layer of the model's project and publish it."""
        self._result({"kind": "layer", "title": str(title), "path": self._existing(path)})

    def _existing(self, path):
        path = Path(path)
        path = (path if path.is_absolute() else self.outputs / path).resolve()
        if not path.is_file():
            raise SwmmvisError(f"{path} is not a file")
        return str(path)

    def _result(self, entry):
        self.results.append(entry)
        self._send(entry)

    def _send(self, entry):
        if not self._publish:
            return
        if self.mode == "isolated":
            # SWMMVis reads these lines from the child's output; they do not reach stdout.log.
            print("@@swmmvis " + json.dumps({"tool": entry}), file=sys.__stdout__, flush=True)
        else:
            call("Tool.publish", **entry)


def load(path, function, module=None):
    """Return a tool's function. A package's tool is imported by its module name; a workspace's
    tool file is imported as a new module each time, so edits apply."""
    if module:
        target = getattr(importlib.import_module(module), function, None)
        if getattr(target, "__swmmvis_tool__", None) is None:
            raise SwmmvisError(f"{module} has no tool {function}")
        return target
    path = str(Path(path).resolve())
    name = "swmmvis_tool_" + hashlib.sha1(path.encode()).hexdigest()[:12]
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    try:
        spec.loader.exec_module(module)
    except BaseException:
        sys.modules.pop(name, None)
        raise
    target = getattr(module, function, None)
    if getattr(target, "__swmmvis_tool__", None) is None:
        raise SwmmvisError(f"{path} has no tool {function}")
    return target


def arguments(function, given, context):
    """The tool's keyword arguments: given values (JSON, by name) converted by their types; a
    missing value gets the type's default."""
    signature = inspect.signature(function, eval_str=True)
    values = {}
    for parameter in list(signature.parameters.values())[1:]:
        kind = parameter.annotation
        value = given.get(parameter.name)
        if isinstance(kind, params.Parameter):
            values[parameter.name] = kind.convert(value, context)
        elif kind in (float, int, bool, str):
            values[parameter.name] = kind(value) if value is not None else parameter.default
        else:
            values[parameter.name] = value
    return values


def call_tool(function, given, context):
    """Validate and call a tool as SWMMVis does; a returned value is published as "Result"."""
    info = function.__swmmvis_tool__
    values = arguments(function, given, context)
    if info.validate is not None:
        reason = info.validate(values)
        if reason:
            raise ToolInputError(f"Invalid input: {reason}")
    result = function(context, **values)
    if result is not None:
        context.result_value("Result", result)
    return result


class Tools:
    """The Analysis Toolbox's Python tools, for scripts: ``swmmvis.app.tools``."""

    def list(self):
        """Every registered Python tool: dicts of ``id``, ``title``, ``file`` and ``module``."""
        return call("Tools.list")

    def run(self, tool_id, /, **values):
        """Run the tool ``tool_id`` (as History names it) in this thread and return its results.

        Values are given by parameter name; a missing one gets its default (the active model,
        the selection, or the declared default). Inside a tool's run the results also go to that
        run's History entry; inside another run they only come back; outside any run the tool's
        outputs folder is the user workspace's ``outputs``. ``isolated=True`` applies to the
        toolbox only: here the tool always runs in this thread.
        """
        spec = call("Tools.get", id=tool_id)
        function = load(spec["file"], spec["function"], spec.get("module"))
        current = _run.active()
        if current is None:
            context = ToolContext(Path(spec["userWorkspace"]), "interactive", None, tool_id,
                                  publish=False)
            context.outputs.mkdir(parents=True, exist_ok=True)
        else:
            context = ToolContext(current.folder, current.mode, current.snapshot, tool_id,
                                  publish=isinstance(current, ToolContext) and current._publish)
        call_tool(function, values, context)
        return context.results
