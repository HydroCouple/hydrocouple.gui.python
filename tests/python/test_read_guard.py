# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Unit tests of swmmvis's read guard on a real borrowed solver.

Run with the bundled runtime: ``python3 -I test_read_guard.py --engine <libopenswmm.engine>
--model <inp> --evidence <folder>``. The engine is loaded the way SWMMVis loads it, opened through
its C API so that no Python object owns it, and borrowed with ``Solver.from_handle`` as
``inst.solver(read=True)`` borrows the live model's engine. Each run keeps its model copy, report
and log in a new folder under ``--evidence``.
"""
import argparse
import ctypes
import datetime
import shutil
import sys
import unittest
from pathlib import Path

ARGS = None
ENGINE = None


class ReadGuardTest(unittest.TestCase):
    """The guard reads through the bindings and refuses anything the catalog marks as a change."""

    def setUp(self):
        from openswmm.engine import Solver
        from swmmvis._guard import ReadOnlyView

        folder = Path(ARGS.run) / self.id().rpartition(".")[2]
        folder.mkdir(parents=True)
        model = folder / "weir_model.inp"
        shutil.copyfile(ARGS.model, model)
        self.handle = ENGINE.swmm_engine_create()
        code = ENGINE.swmm_engine_open(self.handle, str(model).encode(),
                                       str(folder / "weir_model.rpt").encode(),
                                       str(folder / "weir_model.out").encode(), None)
        self.assertEqual(code, 0)
        self.raw = Solver.from_handle(self.handle)
        self.view = ReadOnlyView(self.raw)

    def tearDown(self):
        self.raw.close()
        ENGINE.swmm_engine_close(self.handle)
        ENGINE.swmm_engine_destroy(self.handle)

    def assertRefused(self, action, *words):
        from swmmvis import ReadOnlyError

        with self.assertRaises(ReadOnlyError) as caught:
            action()
        for word in words:
            self.assertIn(word, str(caught.exception))

    def test_reads_follow_the_bindings(self):
        from swmmvis._guard import ReadOnlyView

        weir = self.view.links["W1"].weir
        self.assertEqual(weir.crest_height, 0.5)
        self.assertIsInstance(weir, ReadOnlyView)
        self.assertEqual(len(self.view.links), 2)
        self.assertIn("W1", self.view.links)
        self.assertEqual([link.id for link in self.view.links], ["C1", "W1"])
        self.assertTrue(all(isinstance(link, ReadOnlyView) for link in self.view.links))

    def test_catalog_read_method_is_allowed(self):
        self.assertEqual(self.view.links.get_id(1), "W1")

    def test_property_set_is_refused_and_leaves_the_value(self):
        def write():
            self.view.links["W1"].weir.crest_height = 1.2

        self.assertRefused(write, "WeirView.crest_height", "native_edit")
        self.assertEqual(self.raw.links["W1"].weir.crest_height, 0.5)

    def test_write_method_is_refused(self):
        self.assertRefused(lambda: self.view.links["W1"].set_nodes("J1", "O1"),
                           "Link.set_nodes", "write")
        self.assertRefused(lambda: self.view.advance_to(60.0), "Solver.advance_to", "write")

    def test_structural_method_is_refused(self):
        self.assertRefused(lambda: self.view.links.pop_last(), "Links.pop_last", "structural")
        self.assertEqual(len(self.raw.links), 2)

    def test_file_method_is_refused(self):
        self.assertRefused(lambda: self.view.write("copy.inp"), "Solver.write", "file")

    def test_uncatalogued_callable_is_refused(self):
        self.assertRefused(lambda: self.view.from_handle(0), "Solver.from_handle", "catalog")

    def test_private_member_is_refused(self):
        self.assertRefused(lambda: self.view._borrowed, "Solver._borrowed")

    def test_item_assignment_and_deletion_are_refused(self):
        def assign():
            self.view.links["W1"] = None

        def delete():
            del self.view.links["W1"]

        self.assertRefused(assign, "Links")
        self.assertRefused(delete, "Links")
        self.assertEqual(len(self.raw.links), 2)

    def test_attribute_on_a_view_is_refused(self):
        def assign():
            self.view.note = "x"

        self.assertRefused(assign, "Solver.note")

    def test_view_goes_stale_when_the_borrow_ends(self):
        from openswmm.engine import EngineError

        link = self.view.links["W1"]
        self.raw.close()
        with self.assertRaises(EngineError):
            link.weir.crest_height
        with self.assertRaises(EngineError):
            self.view.links["W1"]


def main():
    global ARGS, ENGINE
    parser = argparse.ArgumentParser()
    parser.add_argument("--engine", required=True)
    parser.add_argument("--model", required=True)
    parser.add_argument("--evidence", required=True)
    ARGS, rest = parser.parse_known_args()
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    ARGS.run = str(Path(ARGS.evidence) / "runs" / stamp)
    Path(ARGS.run).mkdir(parents=True)
    # The application's engine image, loaded first so the bindings bind to it.
    ENGINE = ctypes.CDLL(ARGS.engine, mode=ctypes.RTLD_GLOBAL)
    ENGINE.swmm_engine_create.restype = ctypes.c_void_p
    ENGINE.swmm_engine_open.argtypes = [ctypes.c_void_p] + [ctypes.c_char_p] * 4
    ENGINE.swmm_engine_close.argtypes = [ctypes.c_void_p]
    ENGINE.swmm_engine_destroy.argtypes = [ctypes.c_void_p]
    with open(Path(ARGS.run) / "unittest.log", "w", encoding="utf-8") as log:
        runner = unittest.TextTestRunner(stream=_Tee(log, sys.stderr), verbosity=2)
        result = unittest.main(argv=[sys.argv[0], *rest], testRunner=runner, exit=False).result
    print(f"Evidence: {ARGS.run}")
    sys.exit(0 if result.wasSuccessful() else 1)


class _Tee:
    """Writes to the run's log and to stderr."""

    def __init__(self, *streams):
        self.streams = streams

    def write(self, text):
        for stream in self.streams:
            stream.write(text)

    def flush(self):
        for stream in self.streams:
            stream.flush()


if __name__ == "__main__":
    main()
