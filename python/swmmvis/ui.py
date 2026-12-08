# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Python extensions: ribbon commands, docks and preferences pages written with PySide6.

PySide6 here runs on SWMMVis's own Qt, so its widgets are ordinary parts of SWMMVis's window. An
extension is a class named by an entry point in the ``swmmvis.extensions`` group of an installed
distribution (``name = module:Class``). When SWMMVis starts, it makes each enabled one (Preferences
> Python extensions) and calls its ``setup(ctx)``::

    from PySide6 import QtWidgets
    from swmmvis import ui

    class Selection(ui.DockPanel):
        id, title = "selection", "Selection"

        def create(self):
            self.label = QtWidgets.QLabel("Nothing selected")
            return self.label

    class Demo(ui.Extension):
        def setup(self, ctx):
            dock = Selection()
            ctx.add_action("hello", "Say hello", lambda: print("hello"))
            ctx.add_ribbon_tab("demo", "Demo", {"Greetings": ["hello"]})
            ctx.add_dock(dock)
            ctx.on_selection_changed(
                lambda selection: dock.label.setText(", ".join(s["name"] for s in selection)))

Everything here runs on the GUI thread. Identities are local to the extension; SWMMVis prefixes
them with the extension's name, so two extensions cannot clash. A change to which extensions are
enabled takes effect at the next start.
"""
import importlib
import json
import traceback

import shiboken6
from PySide6 import QtCore, QtGui

from ._errors import HostError
from ._host import call

try:
    import _swmmvis
except ImportError:  # outside SWMMVis
    _swmmvis = None

_AREAS = {"left": 1, "right": 2, "top": 4, "bottom": 8}  # Qt::DockWidgetArea


class Extension:
    """Base class of a Python extension: ``setup(ctx)`` adds its contributions."""

    title = ""

    def setup(self, ctx):
        """Add the extension's actions, ribbon tab, docks and pages through ``ctx``."""


class DockPanel:
    """A dock: ``create()`` returns its widget, once, while the extension is set up."""

    id = ""
    title = ""
    area = "right"  #: left, right, top or bottom

    def create(self):
        raise NotImplementedError


class PreferencesPage:
    """A page of SWMMVis's Preferences: made each time the dialog opens."""

    id = ""
    title = ""

    def create(self):
        """Return the page's widget."""
        raise NotImplementedError

    def apply(self):
        """Apply the page's edits (OK or Apply)."""

    def reset(self):
        """Put the page's controls back to their defaults."""


# Widgets handed to SWMMVis stay referenced here until their C++ objects are destroyed, so Python
# never deletes a widget SWMMVis owns.
_kept = set()


def _hand_over(widget):
    if widget is None:
        raise TypeError("create() returned no widget")
    _kept.add(widget)
    widget.destroyed.connect(lambda *_: _kept.discard(widget))
    return str(shiboken6.getCppPointer(widget)[0])  # text: JSON numbers cannot hold every address


class _Handle:
    """What SWMMVis calls back: ``_swmmvis_call(method, arguments)`` returns JSON."""

    def __init__(self, target=None):
        self.target = target

    def _swmmvis_call(self, method, arguments):
        result = getattr(self, "_" + method)(**json.loads(arguments or "{}"))
        return json.dumps({"result": result})

    def _release(self):
        self.target = None


class _DockHandle(_Handle):
    def _create(self):
        return _hand_over(self.target.create())


class _PageHandle(_Handle):
    def _create(self):
        return _hand_over(self.target.create())

    def _apply(self):
        self.target.apply()

    def _reset(self):
        self.target.reset()


class _SelectionHandle(_Handle):
    def _selection_changed(self, selection):
        self.target(selection)


def _register(kind, spec, handle=None):
    status, text = _swmmvis.register_ui(kind, handle or _Handle(), json.dumps(spec))
    if status:
        raise HostError(text)
    return json.loads(text)["result"]


class Context:
    """What ``setup(ctx)`` adds contributions through."""

    def __init__(self, name, lifetime):
        self.name = name  #: The extension's entry point name; its identities' prefix.
        self._parent = shiboken6.wrapInstance(lifetime, QtCore.QObject)
        self._selections = 0

    def _id(self, local):
        return f"{self.name}.{local}"

    def add_action(self, id, text, callback, tooltip=""):
        """A command (QAction) running ``callback()``; returns the action."""
        action = QtGui.QAction(text, self._parent)
        if tooltip:
            action.setToolTip(tooltip)
        action.triggered.connect(lambda checked=False: callback())
        _register("action", {"id": self._id(id),
                             "address": str(shiboken6.getCppPointer(action)[0])})
        return action

    def add_ribbon_tab(self, id, title, groups):
        """A ribbon tab: ``groups`` maps each group's caption to the action ids it shows."""
        _register("ribbon", {"id": self._id(id), "title": title,
                             "groups": [{"caption": caption,
                                         "actions": [self._id(action) for action in actions]}
                                        for caption, actions in groups.items()]})

    def add_dock(self, panel):
        """A dock made by ``panel.create()``."""
        _register("dock", {"id": self._id(panel.id), "title": panel.title,
                           "area": _AREAS.get(panel.area, 2)}, _DockHandle(panel))

    def add_preferences_page(self, page):
        """A page of SWMMVis's Preferences."""
        _register("preferences", {"id": self._id(page.id), "title": page.title},
                  _PageHandle(page))

    def on_selection_changed(self, callback):
        """Call ``callback(selection)`` when the active model's selection changes; selection is
        a list of ``{"type", "name"}``."""
        self._selections += 1
        _register("selection", {"id": self._id(f"selection{self._selections}")},
                  _SelectionHandle(callback))


_extensions = {}


def _load(extensions):
    """SWMMVis calls this once while it starts, with the enabled extensions as JSON."""
    for item in json.loads(extensions):
        name, target = item["name"], item["target"]
        try:
            module_name, _, class_name = target.partition(":")
            extension = getattr(importlib.import_module(module_name), class_name)()
            extension.setup(Context(name, int(item["lifetime"])))
            _extensions[name] = extension
            call("Ui.status", name=name, state="loaded", reason="")
        except BaseException as error:  # noqa: BLE001 - reported; the others still load
            _swmmvis.write(f"The Python extension {name} ({target}) did not load:\n"
                           f"{traceback.format_exc()}")
            call("Ui.status", name=name, state="failed", reason=f"{type(error).__name__}: {error}")
