# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Tests of swmmvis._qtguard, which keeps foreign Qt bindings out of SWMMVis's process.

Run with the base runtime: ``python3 -I -B test_qtguard.py --evidence <folder>``. Fake packages
named like Qt bindings are written to the run's evidence folder and put ahead on ``sys.path``.
"""
import argparse
import datetime
import importlib
import importlib.util
import sys
import sysconfig
import unittest
from pathlib import Path

from swmmvis import _qtguard

ARGS = None
SITE = Path(sysconfig.get_paths()["purelib"])
FAKES = ("PyQt5", "PyQt6", "PySide2", "PySide6", "shiboken6")


class QtGuardTest(unittest.TestCase):
    def setUp(self):
        self.fake = Path(ARGS.run) / self.id().rsplit(".", 1)[-1]
        for name in FAKES:
            (self.fake / name).mkdir(parents=True, exist_ok=True)
            (self.fake / name / "__init__.py").write_text("FAKE = True\n", encoding="utf-8")
        sys.path.insert(0, str(self.fake))
        self.finder = _qtguard.install()
        self.addCleanup(self.restore)

    def restore(self):
        if str(self.fake) in sys.path:
            sys.path.remove(str(self.fake))
        while self.finder in sys.meta_path:
            sys.meta_path.remove(self.finder)
        for name in FAKES:
            sys.modules.pop(name, None)
        importlib.invalidate_caches()

    def test_foreign_bindings_are_refused(self):
        for name in ("PyQt5", "PyQt6", "PySide2"):
            with self.subTest(name), self.assertRaises(ImportError) as caught:
                importlib.import_module(name)
            self.assertIn("SWMMVis runs on its own Qt", str(caught.exception))
            self.assertIn("PySide6", str(caught.exception))

    def test_pyside6_outside_the_base_is_refused(self):
        for name in ("PySide6", "shiboken6"):
            with self.subTest(name), self.assertRaises(ImportError) as caught:
                importlib.import_module(name)
            self.assertIn(str(self.fake / name), str(caught.exception))

    def test_the_base_pyside6_is_left_to_the_normal_import(self):
        sys.path.remove(str(self.fake))
        importlib.invalidate_caches()
        for name in ("PySide6", "shiboken6"):
            with self.subTest(name):
                self.assertIsNone(self.finder.find_spec(name, None))
                spec = importlib.util.find_spec(name)
                self.assertIsNotNone(spec)
                self.assertTrue(Path(spec.origin).is_relative_to(SITE), spec.origin)

    def test_install_is_idempotent(self):
        self.assertIs(_qtguard.install(), self.finder)
        self.assertEqual(sum(isinstance(f, type(self.finder)) for f in sys.meta_path), 1)


def main():
    global ARGS
    parser = argparse.ArgumentParser()
    parser.add_argument("--evidence", required=True)
    ARGS, rest = parser.parse_known_args()
    stamp = datetime.datetime.now(datetime.UTC).strftime("%Y%m%dT%H%M%S.%fZ")
    ARGS.run = str(Path(ARGS.evidence) / "runs" / stamp)
    Path(ARGS.run).mkdir(parents=True)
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
