# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""SWMMVis Automation's demo extension (package 2d tests).

A ribbon tab with a "Say hello" action, a dock whose label lists the active model's selection, and
a preferences page.
"""
from PySide6 import QtWidgets

from swmmvis import ui


class SelectionDock(ui.DockPanel):
    id = "selection"
    title = "Demo selection"

    def create(self):
        self.label = QtWidgets.QLabel("Nothing selected")
        self.label.setObjectName("demo.selection.label")
        return self.label

    def show(self, selection):
        names = ", ".join(item["name"] for item in selection)
        self.label.setText(names or "Nothing selected")


class Page(ui.PreferencesPage):
    id = "page"
    title = "Demo extension"

    def create(self):
        page = QtWidgets.QWidget()
        page.setObjectName("demo.preferences.page")
        self.option = QtWidgets.QCheckBox("Demo option", page)
        self.option.setObjectName("demo.preferences.option")
        QtWidgets.QVBoxLayout(page).addWidget(self.option)
        return page

    def apply(self):
        self.option.setText("Demo option (applied)")

    def reset(self):
        self.option.setChecked(False)


class Demo(ui.Extension):
    title = "Demo extension"

    def setup(self, ctx):
        self.greetings = 0
        self.dock = SelectionDock()
        ctx.add_action("hello", "Say hello", self.hello, tooltip="Greet from Python")
        ctx.add_ribbon_tab("demo", "Demo", {"Greetings": ["hello"]})
        ctx.add_dock(self.dock)
        ctx.add_preferences_page(Page())
        ctx.on_selection_changed(self.dock.show)

    def hello(self):
        self.greetings += 1
        self.dock.label.setText(f"Hello {self.greetings}")
