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
``label`` (the field's caption; the parameter's name by default) and ``help`` (its tooltip).
"""


class Parameter:
    """Base of the parameter types."""

    def __init__(self, *, label=None, help=""):
        self.label = label
        self.help = help

    def __repr__(self):
        values = ", ".join(f"{k}={v!r}" for k, v in vars(self).items())
        return f"{type(self).__name__}({values})"


class Session(Parameter):
    """An open model; the tool gets its ``swmmvis.Instance``. The active model by default."""

    def __init__(self, *, label=None, help=""):
        super().__init__(label=label, help=help)


class Objects(Parameter):
    """Objects of one category (``node``, ``link``, ``subcatchment`` or ``gage``) by name,
    pre-filled from the selection; a ``str``, or a ``list`` of them when multiple."""

    def __init__(self, category="node", multiple=False, *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.category = category
        self.multiple = multiple


class Layer(Parameter):
    """A map layer of the model's project; the tool gets ``{"id": ..., "title": ...}``."""

    def __init__(self, *, label=None, help=""):
        super().__init__(label=label, help=help)


class Results1D(Parameter):
    """A 1D results file (``.out``); the tool gets its ``pathlib.Path``."""

    def __init__(self, *, label=None, help=""):
        super().__init__(label=label, help=help)


class Results2D(Parameter):
    """A 2D results file; the tool gets its ``pathlib.Path``."""

    def __init__(self, *, label=None, help=""):
        super().__init__(label=label, help=help)


class FileIn(Parameter):
    """An existing file; ``filter`` as in a file dialog, such as ``"CSV (*.csv)"``."""

    def __init__(self, filter="", *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.filter = filter


class FileOut(Parameter):
    """A file to write; a relative path is in the run's outputs folder."""

    def __init__(self, filter="", default="", *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.filter = filter
        self.default = default


class FolderIn(Parameter):
    """An existing folder."""

    def __init__(self, *, label=None, help=""):
        super().__init__(label=label, help=help)


class FolderOut(Parameter):
    """A folder to write into; a relative path is in the run's outputs folder."""

    def __init__(self, default="", *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default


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


class Integer(Parameter):
    """A whole number, with optional limits."""

    def __init__(self, default=0, minimum=None, maximum=None, *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default
        self.minimum = minimum
        self.maximum = maximum


class Boolean(Parameter):
    """A check box."""

    def __init__(self, default=False, *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default


class Text(Parameter):
    """A line of text."""

    def __init__(self, default="", *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default


class Choice(Parameter):
    """One of ``options`` (strings); the first by default."""

    def __init__(self, options=(), default=None, *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.options = options
        self.default = default


class DateTimeRange(Parameter):
    """A start and an end as ISO date-times (``"2026-01-01T00:00"``), UTC wall clock; the tool
    gets ``(datetime, datetime)``."""

    def __init__(self, start=None, end=None, *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.start = start
        self.end = end


class TimeSeriesName(Parameter):
    """The name of one of the model's time series."""

    def __init__(self, default="", *, label=None, help=""):
        super().__init__(label=label, help=help)
        self.default = default
