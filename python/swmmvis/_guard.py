# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The read guard: a view of a borrowed solver that refuses anything that may change the model.

The bindings' catalog (``openswmm/engine/catalog.json``) decides. Reading a catalogued property, a
catalogued navigation (``solver.links``, ``link.weir``) or an item, length, iteration or
membership is allowed; so is calling a method whose catalog ``effect`` is ``read``. Setting or
deleting anything, calling a method whose effect is ``write``, ``structural`` or ``file``, and
calling a public member the catalog does not list are refused with ReadOnlyError. Private members
are refused. Results that are bindings objects come back guarded.

The guard prevents mistakes; it is not a sandbox. The bindings themselves refuse lifecycle calls on
a borrowed engine, refuse other threads, and make views stale when the borrow ends.
"""
import enum
import json
from importlib import resources

from ._errors import ReadOnlyError

_EFFECTS = {
    "write": "changes the model or its state",
    "structural": "changes the model's structure",
    "file": "reads or writes files",
}
_rules = None


def _catalog():
    """(members by (class, name), child class by (class, name)), read once."""
    global _rules
    if _rules is None:
        text = resources.files("openswmm.engine").joinpath("catalog.json").read_text("utf-8")
        data = json.loads(text)
        members = {}
        for member in data["members"]:
            owner, _, name = member["python"].partition(".")
            if name:
                members[(owner, name)] = member
        targets = data["targets"]
        children = {}
        for target in targets.values():
            parent = targets.get(target.get("parent", ""))
            if parent:
                name = target["path"].rpartition(".")[2].removesuffix("[]")
                children[(parent["class"], name)] = target["class"]
        _rules = members, children
    return _rules


def guard(value):
    """Wrap a bindings object (or a list or tuple of them) in a ReadOnlyView."""
    if type(value) in (list, tuple):
        return type(value)(guard(item) for item in value)
    if isinstance(value, (enum.Enum, BaseException, tuple, ReadOnlyView)):
        return value
    if type(value).__module__.startswith("openswmm.engine"):
        return ReadOnlyView(value)
    return value


def _unwrap(value):
    return object.__getattribute__(value, "_target") if isinstance(value, ReadOnlyView) else value


def _owner(target):
    return type(target).__name__


def _lookup(target, name):
    """The catalog entry or child class for name, searching the class and its bases."""
    members, children = _catalog()
    for cls in type(target).__mro__:
        key = (cls.__name__, name)
        if key in members:
            return members[key], None
        if key in children:
            return None, children[key]
    return None, None


class ReadOnlyView:
    """A read-only view of one bindings object; see the module documentation."""

    __slots__ = ("_target",)

    def __init__(self, target):
        object.__setattr__(self, "_target", target)

    def __getattr__(self, name):
        target = object.__getattribute__(self, "_target")
        qualified = f"{_owner(target)}.{name}"
        member, child = _lookup(target, name)
        if member is not None:
            if member["form"] == "property" or member.get("effect") == "read":
                value = getattr(target, name)
                return _read_method(value) if member["form"] == "method" else guard(value)
            effect = member.get("effect")
            raise ReadOnlyError(
                f"{qualified}() {_EFFECTS.get(effect, 'may change the model')} (catalog effect "
                f"'{effect}'); a read lease refuses it. Change the model with "
                f"inst.native_edit(label).")
        if child is not None:
            return guard(getattr(target, name))
        if name.startswith("_"):
            raise ReadOnlyError(f"{qualified} is private; a read lease refuses it.")
        value = getattr(target, name)
        if callable(value):
            raise ReadOnlyError(
                f"{qualified}() is not in the bindings catalog, so a read lease cannot tell "
                f"whether it changes the model; it is refused.")
        return guard(value)

    def __setattr__(self, name, value):
        target = object.__getattribute__(self, "_target")
        raise ReadOnlyError(f"Setting {_owner(target)}.{name} changes the model; a read lease "
                            f"refuses it. Change the model with inst.native_edit(label).")

    def __delattr__(self, name):
        target = object.__getattribute__(self, "_target")
        raise ReadOnlyError(f"Deleting {_owner(target)}.{name} changes the model; a read lease "
                            f"refuses it.")

    def __getitem__(self, key):
        return guard(object.__getattribute__(self, "_target")[_unwrap(key)])

    def __setitem__(self, key, value):
        target = object.__getattribute__(self, "_target")
        raise ReadOnlyError(f"Assigning an item of {_owner(target)} changes the model; a read "
                            f"lease refuses it.")

    def __delitem__(self, key):
        target = object.__getattribute__(self, "_target")
        raise ReadOnlyError(f"Deleting an item of {_owner(target)} changes the model; a read "
                            f"lease refuses it.")

    def __iter__(self):
        return (guard(item) for item in object.__getattribute__(self, "_target"))

    def __len__(self):
        return len(object.__getattribute__(self, "_target"))

    def __contains__(self, item):
        return _unwrap(item) in object.__getattribute__(self, "_target")

    def __bool__(self):
        return bool(object.__getattribute__(self, "_target"))

    def __eq__(self, other):
        return object.__getattribute__(self, "_target") == _unwrap(other)

    def __hash__(self):
        return hash(object.__getattribute__(self, "_target"))

    def __repr__(self):
        return repr(object.__getattribute__(self, "_target"))

    def __dir__(self):
        return dir(object.__getattribute__(self, "_target"))


def _read_method(method):
    """A catalogued read method whose arguments are unwrapped and whose result is guarded."""
    def call(*args, **kwargs):
        return guard(method(*map(_unwrap, args), **{k: _unwrap(v) for k, v in kwargs.items()}))

    call.__name__ = getattr(method, "__name__", "method")
    call.__doc__ = getattr(method, "__doc__", None)
    return call
