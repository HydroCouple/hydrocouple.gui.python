# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Tests of the coupling templates SWMMVis Automation ships, on the bundled base runtime.

Run with the base runtime: ``python3 -I -B test_coupling_templates.py --evidence <folder>``. The
templates and their manifest (``swmmvis/templates/coupling/templates.json``) are read from the
runtime's ``swmmvis`` package, as New Coupling Run reads them.
"""
import argparse
import ast
import datetime
import json
import sys
import unittest
from pathlib import Path

import swmmvis

ARGS = None
FOLDER = Path(swmmvis.__file__).parent / "templates" / "coupling"
SHIPPED = {"two_engine_exchange.py", "external_inflow.py", "control_loop.py", "split_peers.py",
           "runtime_2d.py", "participant_inflow.py"}
PARTICIPANTS = {"participant_inflow.py"}  # "kind": "participant": run participants (mode B)


class CouplingTemplatesTest(unittest.TestCase):
    """What New Coupling Run offers: the manifest and the template files."""

    def setUp(self):
        self.manifest = json.loads((FOLDER / "templates.json").read_text(encoding="utf-8"))
        self.templates = self.manifest["templates"]

    def test_manifest_lists_exactly_the_shipped_templates(self):
        listed = [template["file"] for template in self.templates]
        self.assertEqual(len(listed), len(set(listed)))
        self.assertEqual(set(listed), {path.name for path in FOLDER.glob("*.py")})
        self.assertEqual(set(listed), SHIPPED)

    def test_entries_are_complete(self):
        for template in self.templates:
            with self.subTest(template["file"]):
                self.assertTrue(template["title"].strip())
                self.assertTrue(template["description"].strip())
                self.assertIsInstance(template["parameters"], dict)
                json.dumps(template["parameters"])
                if template.get("kind", "coupling") == "participant":
                    # Attached to the active model's own runs: no roles, no mode.
                    self.assertIn(template["file"], PARTICIPANTS)
                    self.assertEqual(template["roles"], [])
                    self.assertGreaterEqual(template["interval"], 0)
                    self.assertNotIn("mode", template)
                    continue
                self.assertEqual(template.get("kind", "coupling"), "coupling")
                roles = template["roles"]
                self.assertTrue(roles)
                self.assertEqual(len(roles), len(set(roles)))
                self.assertTrue(all(isinstance(r, str) and r.strip() for r in roles))
                self.assertGreater(template["interval"], 0)
                self.assertIn(template["mode"], ("job", "isolated"))

    def test_templates_parse_and_use_swmmvis_coupling(self):
        for path in sorted(FOLDER.glob("*.py")):
            with self.subTest(path.name):
                tree = ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
                self.assertTrue(ast.get_docstring(tree))
                if path.name in PARTICIPANTS:
                    # A participant's driver defines participant(config).
                    functions = {node.name for node in tree.body
                                 if isinstance(node, ast.FunctionDef)}
                    self.assertIn("participant", functions)
                    continue
                imports = {alias.name for node in ast.walk(tree)
                           if isinstance(node, ast.ImportFrom) and node.module == "swmmvis"
                           for alias in node.names}
                self.assertIn("coupling", imports)

    def test_roles_are_the_ones_the_template_asks_for(self):
        for template in self.templates:
            with self.subTest(template["file"]):
                text = (FOLDER / template["file"]).read_text(encoding="utf-8")
                for role in template["roles"]:
                    self.assertIn(f'"{role}"', text)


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
