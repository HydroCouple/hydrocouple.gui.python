# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The ``tool`` decorator: a function with typed parameters becomes an Analysis Toolbox tool."""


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

