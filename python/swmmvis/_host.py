# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Calls into SWMMVis through the built-in ``_swmmvis`` module.

``_swmmvis.call(method, arguments)`` takes JSON arguments and returns ``(status, text)``: status 0
with ``{"result": value}`` as JSON, otherwise an error status and its text. The GIL is released
while SWMMVis handles the call.
"""
import json

from ._errors import GuiThreadError, HostError

try:
    import _swmmvis
except ImportError:  # outside SWMMVis, for example in an isolated run
    _swmmvis = None

_ERRORS = {1: HostError, 2: GuiThreadError}


def call(method, **arguments):
    """Call ``method`` in SWMMVis and return its decoded result."""
    if _swmmvis is None:
        raise HostError(f"{method} needs SWMMVis: swmmvis.app works only inside the application")
    status, text = _swmmvis.call(method, json.dumps(arguments))
    if status:
        raise _ERRORS.get(status, HostError)(text)
    return json.loads(text)["result"]


def on_gui_thread():
    """Whether this thread is SWMMVis's GUI thread."""
    return _swmmvis is not None and call("Host.on_gui_thread")


def run_on_gui(function):
    """Call ``function()`` on SWMMVis's GUI thread and return its result or raise its exception."""
    if _swmmvis is None:
        raise HostError("run_on_gui needs SWMMVis")
    if on_gui_thread():
        return function()
    return _swmmvis.run_on_gui(function)
