# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Keep foreign Qt bindings out of SWMMVis's process.

SWMMVis runs on its own Qt, and the base runtime's PySide6 runs on that same Qt. Another binding
(PyQt5, PyQt6, PySide2), or a PySide6 or shiboken6 that is not the base's, would load a second Qt
into the process. :func:`install` puts a finder first on ``sys.meta_path`` that refuses them with
the reason; SWMMVis installs it when Python starts inside the application. Isolated runs are
separate processes and are not affected.
"""
import importlib.machinery
import sys
import sysconfig
from pathlib import Path

FOREIGN = frozenset({"PyQt5", "PyQt6", "PySide2"})
OWN = frozenset({"PySide6", "shiboken6"})


def _base_sites():
    paths = sysconfig.get_paths(vars={"base": sys.base_prefix, "platbase": sys.base_prefix})
    return {Path(paths["purelib"]).resolve(), Path(paths["platlib"]).resolve()}


class QtGuard:
    """Refuses Qt bindings other than the base runtime's PySide6; otherwise finds nothing."""

    def __init__(self):
        self.base = _base_sites()

    def find_spec(self, fullname, path=None, target=None):
        top = fullname.partition(".")[0]
        if top in FOREIGN:
            raise ImportError(f"{top} cannot be used inside SWMMVis: SWMMVis runs on its own Qt, "
                              "and another Qt binding would load a second Qt into it. Use "
                              "PySide6, which SWMMVis ships.", name=fullname)
        if fullname in OWN:
            spec = importlib.machinery.PathFinder.find_spec(fullname, path)
            if spec is not None and spec.origin:
                origin = Path(spec.origin).resolve()
                if not any(origin.is_relative_to(base) for base in self.base):
                    raise ImportError(f"{fullname} at {origin.parent} cannot be used inside "
                                      "SWMMVis: SWMMVis runs on its own Qt; use the PySide6 it "
                                      "ships.", name=fullname)
        return None


def install():
    """Put the guard first on ``sys.meta_path`` (once) and return it."""
    for finder in sys.meta_path:
        if isinstance(finder, QtGuard):
            return finder
    finder = QtGuard()
    sys.meta_path.insert(0, finder)
    return finder
