# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Run as a job: the live engine is refused off the GUI thread, and inst.apply edits it there."""
import json
import threading

from swmmvis import GuiThreadError, app, current_run

record = {"thread": threading.get_ident(), "main_thread": threading.main_thread().ident}
inst = app.active_instance()  # a query: answered on the GUI thread for the job
record["instance"] = inst.title
for name, scope in (("solver", lambda: inst.solver(read=True)),
                    ("native_edit", lambda: inst.native_edit("Not from a job"))):
    try:
        with scope():
            record[name] = "lent"
    except GuiThreadError as error:
        record[name] = str(error)


def raise_crest(s):
    s.links["W1"].weir.crest_height = 0.9
    return s.links["W1"].weir.crest_height


record["applied"] = inst.apply("Raise the crest from a job", raise_crest)
record["crest_after"] = inst.attributes("link", "W1")
current_run().progress(0.5, "half way")
print("job finished")
(current_run().outputs / "job.json").write_text(json.dumps(record, indent=2), encoding="utf-8")
