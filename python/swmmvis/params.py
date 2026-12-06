# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Parameter types of Python tools: each annotation is one field of the tool's panel.

::

    from swmmvis import tool, params as p

    @tool(title="Peak flow summary", tags=["results"])
    def run(ctx, nodes: p.Objects("node", multiple=True), threshold: p.Float(0.5, unit="cms")):
        ...

SWMMVis reads these annotations from the file's syntax tree without importing it, so their
arguments must be literals (numbers, strings, lists, True, False, None). Every type also takes
``label`` (the field's caption; the parameter's name by default) and ``help`` (shown under the
field and as its tooltip).

When the tool runs, each type turns the panel's value into what the tool gets (``convert``).
"""
import datetime
from pathlib import Path


class Parameter:
    """Base of the parameter types."""

    def __init__(self, *, label=None, help=""):
        self.label = label
        self.help = help

    def __repr__(self):
        values = ", ".join(f"{k}={v!r}" for k, v in vars(self).items())
        return f"{type(self).__name__}({values})"

    def convert(self, value, context):
        """What the tool gets for the panel's value; context is the run's ToolContext."""
        return value


class Session(Parameter):
    """An open model; the tool gets its ``swmmvis.Instance``. The active model by default."""

    def __init__(self, *, label=None, help=""):
        super().__init__(label=label, help=help)

    def convert(self, value, context):
        if context.mode == "isolated":
            return None  # an isolated run has no live model; it has ctx.snapshot
        from ._model import App

        app = App()
        if not value:
            return app.active_instance()
        for instance in app.instances():
            if instance.id == value:
                return instance
        from ._errors import SwmmvisError

        raise SwmmvisError(f"The model {value} is not open")


class Objects(Parameter):
    """Objects of one category (``node``, ``link``, ``subcatchment`` or ``gage``) by name,
    pre-filled from the selection; a ``str``, or a ``list`` of them when multiple."""

    def __init__(self, category="node", multiple=False, *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.category = category
        self.multiple = multiple

    def convert(self, value, context):
        if value is None and context.mode != "isolated":
            from ._model import App

            instance = App().active_instance()  # the selection, as the panel fills it
            value = getattr(instance.selection, self.category + "s") if instance else []
        names = [str(v) for v in value] if isinstance(value, (list, tuple)) else (
            [str(value)] if value else [])
        return names if self.multiple else (names[0] if names else "")


class Layer(Parameter):
    """A map layer of the model's project; the tool gets ``{"id": ..., "title": ...}``."""

    def __init__(self, *, label=None, help=""):
        super().__init__(label=label, help=help)

    def convert(self, value, context):
        return dict(value) if value else None


class Results1D(Parameter):
    """A 1D results file (``.out``); the tool gets its ``pathlib.Path``."""

    def __init__(self, *, label=None, help=""):
        super().__init__(label=label, help=help)

    def convert(self, value, context):
        return Path(value) if value else None


class Results2D(Parameter):
    """A 2D results file; the tool gets its ``pathlib.Path``."""

    def __init__(self, *, label=None, help=""):
        super().__init__(label=label, help=help)

    def convert(self, value, context):
        return Path(value) if value else None


class FileIn(Parameter):
    """An existing file; ``filter`` as in a file dialog, such as ``"CSV (*.csv)"``."""

    def __init__(self, filter="", *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.filter = filter

    def convert(self, value, context):
        return Path(value) if value else None


class FileOut(Parameter):
    """A file to write; a relative path is in the run's outputs folder."""

    def __init__(self, filter="", default="", *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.filter = filter
        self.default = default

    def convert(self, value, context):
        path = Path(value or self.default)
        return path if path.is_absolute() else context.outputs / path


class FolderIn(Parameter):
    """An existing folder."""

    def __init__(self, *, label=None, help=""):
        super().__init__(label=label, help=help)

    def convert(self, value, context):
        return Path(value) if value else None


class FolderOut(Parameter):
    """A folder to write into; a relative path is in the run's outputs folder."""

    def __init__(self, default="", *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default

    def convert(self, value, context):
        path = Path(value or self.default)
        return path if path.is_absolute() else context.outputs / path


class Float(Parameter):
    """A number, with optional limits, a unit shown beside it and the decimals shown."""

    def __init__(self, default=0.0, minimum=None, maximum=None, unit="", decimals=3, *,
                 label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default
        self.minimum = minimum
        self.maximum = maximum
        self.unit = unit
        self.decimals = decimals

    def convert(self, value, context):
        return float(self.default if value is None else value)


class Integer(Parameter):
    """A whole number, with optional limits."""

    def __init__(self, default=0, minimum=None, maximum=None, *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default
        self.minimum = minimum
        self.maximum = maximum

    def convert(self, value, context):
        return int(self.default if value is None else value)


class Boolean(Parameter):
    """A check box."""

    def __init__(self, default=False, *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default

    def convert(self, value, context):
        return bool(self.default if value is None else value)


class Text(Parameter):
    """A line of text."""

    def __init__(self, default="", *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default

    def convert(self, value, context):
        return str(self.default if value is None else value)


class Choice(Parameter):
    """One of ``options`` (strings); the first by default."""

    def __init__(self, options=(), default=None, *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.options = options
        self.default = default

    def convert(self, value, context):
        if value is None:
            value = self.default if self.default is not None else self.options[0]
        return str(value)


class DateTimeRange(Parameter):
    """A start and an end as ISO date-times (``"2026-01-01T00:00"``), UTC wall clock; the tool
    gets ``(datetime, datetime)``."""

    def __init__(self, start=None, end=None, *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.start = start
        self.end = end

    def convert(self, value, context):
        start, end = value if value else (self.start, self.end)
        return (datetime.datetime.fromisoformat(start), datetime.datetime.fromisoformat(end))


class TimeSeriesName(Parameter):
    """The name of one of the model's time series."""

    def __init__(self, default="", *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default

    def convert(self, value, context):
        return str(self.default if value is None else value)
