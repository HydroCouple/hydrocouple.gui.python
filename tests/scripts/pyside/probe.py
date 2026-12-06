# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""PySide6 inside SWMMVis (package 2d.1, in-app test): run interactively, ``probe.py <results>``.

Records where PySide6 comes from, the loaded QtCore images, whether QApplication.instance() is
SWMMVis's, and the refusal of ``import PyQt6``. Adds a dock with a label and an action whose
triggered signal runs a Python slot, which the C++ driver checks.
"""
import builtins
import ctypes
import json
import sys
import traceback
from pathlib import Path

out = Path(sys.argv[1])
results = {}


def qt_images():
    libc = ctypes.CDLL(None)
    libc._dyld_image_count.restype = ctypes.c_uint32
    libc._dyld_get_image_name.restype = ctypes.c_char_p
    libc._dyld_get_image_name.argtypes = [ctypes.c_uint32]
    names = [libc._dyld_get_image_name(i).decode() for i in range(libc._dyld_image_count())]
    return sorted(name for name in names if "/Qt" in name and ".framework/" in name)


try:
    import PySide6
    import shiboken6
    from PySide6 import QtCore, QtGui, QtWidgets

    results["imported"] = True
    results["pysideFile"] = PySide6.__file__
    results["shibokenFile"] = shiboken6.__file__
    results["pyside"] = PySide6.__version__
    results["qtRuntime"] = QtCore.qVersion()
    results["qtCompiled"] = QtCore.__version__
    app = QtWidgets.QApplication.instance()
    results["application"] = type(app).__name__ if app is not None else None
    mains = [w for w in QtWidgets.QApplication.topLevelWidgets()
             if isinstance(w, QtWidgets.QMainWindow)]
    main = max(mains, key=lambda w: len(w.findChildren(QtWidgets.QDockWidget)))
    results["mainWindowClass"] = main.metaObject().className()
    dock = QtWidgets.QDockWidget("PySide6 probe", main)
    dock.setObjectName("pyside.probe.dock")
    label = QtWidgets.QLabel("Hello from PySide6")
    label.setObjectName("pyside.probe.label")
    dock.setWidget(label)
    main.addDockWidget(QtCore.Qt.DockWidgetArea.RightDockWidgetArea, dock)
    action = QtGui.QAction("PySide6 probe action", dock)
    action.setObjectName("pyside.probe.action")

    def on_triggered():
        label.setText("Triggered from C++")

    action.triggered.connect(on_triggered)
    dock.addAction(action)
    builtins._pyside_probe = (dock, label, action, on_triggered)  # alive after the script ends
except BaseException:  # noqa: BLE001 (the probe records any failure for the test to read)
    results["imported"] = results.get("imported", False)
    results["error"] = traceback.format_exc()
try:
    import PyQt6  # noqa: F401
    results["pyqt6"] = "imported"
except ImportError as error:
    results["pyqt6"] = str(error)
results["qtFrameworks"] = qt_images()
out.write_text(json.dumps(results, indent=1), encoding="utf-8")
