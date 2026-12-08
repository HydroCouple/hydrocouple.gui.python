# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Tests of swmmvis._imports: where a run's imports come from.

Run with the base runtime: ``python3 -I -B test_imports.py --evidence <folder>``. Each test copies
the fixture workspace ``tests/data/workspaces/imports`` into the run's evidence folder and writes
its probe scripts there.
"""
import argparse
import datetime
import importlib
import shutil
import sys
import unittest
from pathlib import Path

from swmmvis import _console, _imports

ARGS = None
FIXTURE = Path(__file__).resolve().parents[1] / "data" / "workspaces" / "imports"
WORKSPACE_MODULES = ("common", "helper", "pkg", "tools", "probe_imports", "tool_helper",
                     "installed_pkg")


class ImportsTest(unittest.TestCase):
    def setUp(self):
        self.root = Path(ARGS.run) / self.id().rsplit(".", 1)[-1] / "workspace"
        shutil.copytree(FIXTURE, self.root)
        self.path = list(sys.path)
        self.addCleanup(self.restore)
        (self.root / "analysis" / "probe_imports.py").write_text(
            "import sys\n\nimport common\nimport helper\n\n"
            "RESULT = {'helper': helper.VALUE, 'common': common.NAME, 'path': sys.path[:3]}\n",
            encoding="utf-8")
        (self.root / "pkg" / "probe.py").write_text(
            "from . import util\nfrom .util import NAME\n\n"
            "RESULT = {'util': util.NAME, 'name': NAME, 'module': __name__, "
            "'package': __package__}\n",
            encoding="utf-8")

    def restore(self):
        sys.path[:] = self.path
        for name in list(sys.modules):
            if name.split(".")[0] in WORKSPACE_MODULES:
                del sys.modules[name]
        importlib.invalidate_caches()

    def test_a_script_outside_a_package_runs_by_path(self):
        self.assertEqual(_imports.package_of(self.root / "analysis" / "main.py", self.root),
                         (None, self.root / "analysis"))

    def test_a_script_in_a_package_runs_as_its_module(self):
        self.assertEqual(_imports.package_of(self.root / "pkg" / "report.py", self.root),
                         ("pkg.report", self.root))
        self.assertEqual(_imports.package_of(self.root / "tools" / "import_tools.py", self.root),
                         ("tools.import_tools", self.root))

    def test_the_workspace_root_is_never_part_of_a_package(self):
        (self.root / "__init__.py").write_text("", encoding="utf-8")
        self.assertEqual(_imports.package_of(self.root / "common.py", self.root),
                         (None, self.root))
        self.assertEqual(_imports.package_of(self.root / "pkg" / "util.py", self.root),
                         ("pkg.util", self.root))

    def test_a_folder_that_is_not_a_name_makes_no_package(self):
        folder = self.root / "my-scripts"
        folder.mkdir()
        (folder / "__init__.py").write_text("", encoding="utf-8")
        (folder / "run.py").write_text("", encoding="utf-8")
        self.assertEqual(_imports.package_of(folder / "run.py", self.root), (None, folder))

    def test_siblings_and_the_workspace_root_import(self):
        script = self.root / "analysis" / "probe_imports.py"
        result = _imports.run(script, self.root)["RESULT"]
        self.assertEqual(result["helper"], "first")
        self.assertEqual(result["common"], "common")
        self.assertEqual(result["path"][:2], [str(self.root / "analysis"), str(self.root)])

    def test_the_path_comes_back_after_the_run(self):
        script = self.root / "analysis" / "grows_path.py"
        script.write_text("import sys\n\nsys.path.append('added by the script')\n",
                          encoding="utf-8")
        before = list(sys.path)
        _imports.run(script, self.root)
        self.assertEqual(sys.path, before)
        with self.assertRaises(RuntimeError), _imports.paths(script, self.root):
            raise RuntimeError("the run failed")
        self.assertEqual(sys.path, before)

    def test_a_package_script_uses_relative_imports(self):
        result = _imports.run(self.root / "pkg" / "probe.py", self.root)["RESULT"]
        self.assertEqual(result, {"util": "pkg.util", "name": "pkg.util", "module": "__main__",
                                  "package": "pkg"})

    def test_an_edited_module_is_read_again_on_the_next_run(self):
        script = self.root / "analysis" / "probe_imports.py"
        self.assertEqual(_imports.run(script, self.root)["RESULT"]["helper"], "first")
        (self.root / "analysis" / "helper.py").write_text('VALUE = "second, edited"\n',
                                                         encoding="utf-8")
        self.assertEqual(_imports.run(script, self.root)["RESULT"]["helper"], "second, edited")

    def test_modules_outside_the_workspace_are_kept(self):
        # A workspace folder above the runtime (the home folder, say) must not drop the
        # runtime's own modules.
        kept = {name: sys.modules[name] for name in ("json", "swmmvis", "swmmvis._console")}
        _imports.forget([Path(sys.prefix).parent, Path(_console.__file__).parents[3]])
        for name, module in kept.items():
            with self.subTest(name):
                self.assertIs(sys.modules.get(name), module)

    def test_an_environments_packages_are_kept(self):
        # Environments put their site-packages on sys.path directly, maybe inside the workspace.
        packages = self.root / "envs" / "ws" / "lib" / "python3.13" / "site-packages"
        packages.mkdir(parents=True)
        (packages / "installed_pkg.py").write_text("X = 1\n", encoding="utf-8")
        sys.path.append(str(packages))
        module = importlib.import_module("installed_pkg")
        _imports.forget([self.root])
        self.assertIs(sys.modules.get("installed_pkg"), module)

    def test_a_workspace_tool_imports_beside_it_and_relatively(self):
        path = self.root / "tools" / "import_tools.py"
        with _imports.paths(path, self.root) as module:
            self.assertEqual(module, "tools.import_tools")
            loaded = importlib.import_module(module)
        self.assertEqual(loaded.tool_helper.TEXT, "tool helper")
        self.assertEqual(loaded.relative_helper.TEXT, "tool helper")
        self.assertEqual(loaded.common.NAME, "common")

    def test_a_relative_import_outside_a_package_says_what_to_do(self):
        script = self.root / "analysis" / "relative.py"
        with self.assertRaises(ImportError) as caught:
            _imports.run(script, self.root)
        text = _console.format_error(caught.exception, str(script))
        self.assertIn("attempted relative import with no known parent package", text)
        self.assertIn("relative.py is not in a package", text)
        self.assertIn("__init__.py", text)

    def test_the_workspace_is_read_from_the_run_record(self):
        folder = self.root / ".swmmvis" / "runs" / "one"
        folder.mkdir(parents=True)
        self.assertIsNone(_imports.recorded_workspace(folder))
        (folder / "run.json").write_text(f'{{"workspace": "{self.root.as_posix()}"}}',
                                         encoding="utf-8")
        self.assertEqual(_imports.recorded_workspace(folder), self.root)
        (folder / "run.json").write_text('{"workspace": ""}', encoding="utf-8")
        self.assertIsNone(_imports.recorded_workspace(folder))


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
