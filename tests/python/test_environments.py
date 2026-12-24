# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Tests of swmmvis's environment tool (``python -m swmmvis._envtool``) on the bundled base runtime.

Run with the base runtime: ``python3 -I -B test_environments.py --evidence <folder>``. Each run
gets a new folder with one sub-folder per test holding its environments, dummy wheels and a log of
every tool command. Nothing touches the network: every pip command gets ``--no-index``, and
environments are created and checked with an unreachable proxy set. The base runtime must be
unchanged afterwards.
"""
import argparse
import contextlib
import datetime
import io
import json
import os
import subprocess
import sys
import sysconfig
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
from dummy_wheels import make_wheel

ARGS = None
BASE = Path(sys.base_prefix)
SITE = Path(sysconfig.get_paths()["purelib"])
CONSTRAINTS = BASE.parent / "constraints.txt"
# Any attempt to reach the network fails at once through this proxy.
OFFLINE = dict(os.environ, HTTP_PROXY="http://127.0.0.1:9", HTTPS_PROXY="http://127.0.0.1:9",
               ALL_PROXY="http://127.0.0.1:9")


def listing(root):
    """Every file under root with its size and modification time."""
    return sorted((str(p), p.stat().st_size, p.stat().st_mtime_ns)
                  for p in Path(root).rglob("*") if p.is_file())


def python_of(env):
    return Path(env) / ("Scripts/python.exe" if os.name == "nt" else "bin/python3")


class EnvironmentToolTest(unittest.TestCase):
    """Environments made from the base: offline creation, protected set, status, operations."""

    @classmethod
    def setUpClass(cls):
        cls.before = listing(BASE)

    @classmethod
    def tearDownClass(cls):
        after = listing(BASE)
        if after != cls.before:
            changed = sorted(set(after) ^ set(cls.before))[:20]
            raise AssertionError(f"The base runtime changed: {changed}")

    def setUp(self):
        self.folder = Path(ARGS.run) / self.id().rpartition(".")[2]
        self.folder.mkdir(parents=True)
        self.wheels = self.folder / "wheels"
        self.log = self.folder / "commands.log"

    def run_logged(self, command, env=None, input=None, cwd=None):
        result = subprocess.run([str(c) for c in command], capture_output=True, text=True,
                                env=env, timeout=300, input=input, cwd=cwd, check=False)
        with open(self.log, "a", encoding="utf-8") as log:
            log.write(f"$ {' '.join(str(c) for c in command)}\nexit {result.returncode}\n"
                      f"{result.stdout}{result.stderr}\n")
        return result

    def tool(self, *args, env=None):
        return self.run_logged([sys.executable, "-I", "-B", "-m", "swmmvis._envtool", *args],
                               env=env)

    def create(self, name="env"):
        env = self.folder / name
        result = self.tool("create", env, env=OFFLINE)
        self.assertEqual(result.returncode, 0, result.stderr)
        return env

    def status(self, env, *extra):
        result = self.tool("status", env, *extra, env=OFFLINE)
        self.assertEqual(result.returncode, 0, result.stderr)
        return json.loads(result.stdout)

    def install(self, env, *packages):
        result = self.tool("pip", env, "--offline", "--", "install", "--find-links", self.wheels,
                           *packages)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_create_offline_is_ready(self):
        env = self.create()
        self.assertEqual(self.status(env)["status"], "Ready")
        config = env / ("pip.ini" if os.name == "nt" else "pip.conf")
        self.assertIn(CONSTRAINTS.as_uri(), config.read_text(encoding="utf-8"))
        pins = CONSTRAINTS.read_text(encoding="utf-8")
        for name in ("openswmm==", "swmmvis==", "numpy==", "pip==", "pyside6_essentials==",
                     "shiboken6=="):
            self.assertIn(name, pins)
        probe = self.run_logged([python_of(env), "-I", "-B", "-c",
                                 "import openswmm, sys; print(openswmm.__file__); print(sys.prefix)"])
        self.assertEqual(probe.returncode, 0, probe.stderr)
        module, prefix = probe.stdout.splitlines()
        self.assertTrue(Path(module).is_relative_to(SITE))
        self.assertEqual(Path(prefix).resolve(), env.resolve())

    def test_pip_configuration_survives_a_space_in_the_runtime_folder(self):
        """pip splits a configuration value on spaces; Windows installs under Program Files."""
        from swmmvis import _envtool
        env = self.create()
        runtime = self.folder / "Program Files" / "runtime"
        make_wheel(runtime / "wheels", "demo_pkg", "1.0")
        make_wheel(runtime / "wheels", "demo_pkg", "2.0")
        constraints = runtime / "constraints.txt"
        constraints.write_text(CONSTRAINTS.read_text(encoding="utf-8") + "demo_pkg==1.0\n",
                               encoding="utf-8")
        with mock.patch.object(_envtool, "WHEELS", runtime / "wheels"), \
                mock.patch.object(_envtool, "CONSTRAINTS", constraints):
            _envtool.write_config(env)
        # No --find-links here: the wheel folder and the pin both come from the configuration.
        result = self.tool("pip", env, "--offline", "--", "install", "demo_pkg")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        probe = self.run_logged([python_of(env), "-I", "-B", "-c",
                                 "import importlib.metadata as m; print(m.version('demo_pkg'))"])
        self.assertEqual(probe.stdout.strip(), "1.0", probe.stderr)

    def test_ruff_is_protected_and_formats_offline(self):
        self.assertIn("ruff==", CONSTRAINTS.read_text(encoding="utf-8"))
        self.assertTrue(list((CONSTRAINTS.parent / "wheels").glob("ruff-*.whl")))
        ruff = BASE / ("Scripts/ruff.exe" if os.name == "nt" else "bin/ruff")
        formatted = self.run_logged([ruff, "format", "--no-cache", "--stdin-filename", "probe.py",
                                     "-"], env=OFFLINE, input="x=( 1,2 )\n", cwd=self.folder)
        self.assertEqual(formatted.returncode, 0, formatted.stderr)
        self.assertEqual(formatted.stdout, "x = (1, 2)\n")
        checked = self.run_logged([ruff, "check", "--no-cache", "--output-format", "json",
                                   "--exit-zero", "--stdin-filename", "probe.py", "-"],
                                  env=OFFLINE, input="import os\n", cwd=self.folder)
        self.assertEqual(checked.returncode, 0, checked.stderr)
        self.assertEqual([d["code"] for d in json.loads(checked.stdout)], ["F401"])
        self.assertFalse((self.folder / ".ruff_cache").exists())
        env = self.create()
        make_wheel(self.wheels, "ruff", "0.0.1")
        refused = self.tool("pip", env, "--offline", "--", "install", "--find-links", self.wheels,
                            "ruff==0.0.1")
        self.assertNotEqual(refused.returncode, 0)
        self.assertIn("constraint", refused.stdout + refused.stderr)

    def test_debugpy_is_protected_and_importable(self):
        self.assertIn("debugpy==", CONSTRAINTS.read_text(encoding="utf-8"))
        self.assertTrue(list((CONSTRAINTS.parent / "wheels").glob("debugpy-*.whl")))
        env = self.create()
        probe = self.run_logged([python_of(env), "-I", "-B", "-c",
                                 "import debugpy; print(debugpy.__file__)"])
        self.assertEqual(probe.returncode, 0, probe.stderr)
        self.assertTrue(Path(probe.stdout.strip()).is_relative_to(SITE))
        # Pure Python only: the pure wheel's attach-by-pid injection helpers (three platforms'
        # binaries) and its stale cp39 Windows modules are removed at staging. The debuggee
        # connects and is never attached by pid, and pydevd runs on sys.monitoring.
        package = SITE / "debugpy"
        self.assertFalse((package / "_vendored" / "pydevd" / "pydevd_attach_to_process").exists())
        native = {".so", ".dylib", ".dll", ".exe", ".pyd", ".pdb"}
        self.assertEqual([p for p in package.rglob("*") if p.suffix in native], [])
        make_wheel(self.wheels, "debugpy", "0.0.1")
        refused = self.tool("pip", env, "--offline", "--", "install", "--find-links", self.wheels,
                            "debugpy==0.0.1")
        self.assertNotEqual(refused.returncode, 0)
        self.assertIn("constraint", refused.stdout + refused.stderr)

    def test_replacing_openswmm_is_refused_by_pip(self):
        env = self.create()
        make_wheel(self.wheels, "openswmm", "9.9.9")
        refused = self.tool("pip", env, "--offline", "--", "install", "--find-links", self.wheels,
                            "openswmm==9.9.9")
        self.assertNotEqual(refused.returncode, 0)
        self.assertIn("constraint", refused.stdout + refused.stderr)
        upgrade = self.tool("pip", env, "--offline", "--", "install", "--find-links", self.wheels,
                            "--upgrade", "openswmm")
        self.assertEqual(upgrade.returncode, 0, upgrade.stderr)
        self.assertEqual(self.status(env)["status"], "Ready")

    def test_shadowed_protected_package_is_incompatible(self):
        env = self.create()
        make_wheel(self.wheels, "numpy", "1.0")
        # Bypass the environment's pip configuration, as a user could from a terminal.
        bypass = dict(os.environ, PIP_CONFIG_FILE=os.devnull)
        forced = self.run_logged([python_of(env), "-I", "-B", "-m", "pip", "install", "--no-index",
                                  "--find-links", self.wheels, "numpy==1.0"], env=bypass)
        self.assertEqual(forced.returncode, 0, forced.stderr)
        status = self.status(env)
        self.assertEqual(status["status"], "Incompatible")
        self.assertTrue(any("numpy" in r and "1.0" in r for r in status["reasons"]), status)

    def test_foreign_qt_binding_is_incompatible(self):
        env = self.create()
        make_wheel(self.wheels, "PyQt6", "1.0")
        self.install(env, "PyQt6")
        status = self.status(env)
        self.assertEqual(status["status"], "Incompatible")
        self.assertTrue(any("PyQt6" in r for r in status["reasons"]), status)

    def test_own_pyside6_is_incompatible(self):
        # The base's PySide6 runs on SWMMVis's Qt; an environment's own would bring another.
        self.assertFalse(list((CONSTRAINTS.parent / "wheels").glob("pyside6*")))
        env = self.create()
        make_wheel(self.wheels, "PySide6", "9.9.9")
        self.install(env, "PySide6")
        status = self.status(env)
        self.assertEqual(status["status"], "Incompatible")
        self.assertTrue(any("PySide6" in r for r in status["reasons"]), status)

    def test_moved_base_is_broken_and_repair_fixes_it(self):
        env = self.create()
        config = env / "pyvenv.cfg"
        lines = config.read_text(encoding="utf-8").splitlines()
        moved = [f"home = {self.folder / 'moved' / 'bin'}" if line.startswith("home") else line
                 for line in lines]
        config.write_text("\n".join(moved) + "\n", encoding="utf-8")
        status = self.status(env)
        self.assertEqual(status["status"], "Broken")
        self.assertTrue(status["reasons"], status)
        repaired = self.tool("repair", env)
        self.assertEqual(repaired.returncode, 0, repaired.stderr)
        self.assertEqual(self.status(env)["status"], "Ready")

    def test_repair_points_the_interpreter_at_this_base(self):
        # An environment made by a SWMMVis that has since moved, or by another copy of it, names
        # the old Python: in pyvenv.cfg, which a Windows launcher reads, and elsewhere also in
        # the link bin/python3. Repair must renew both; venv's own upgrade leaves an existing
        # link alone.
        env = self.create()
        config = env / "pyvenv.cfg"
        old = self.folder / "old-swmmvis" / "python" / ("" if os.name == "nt" else "bin")
        lines = config.read_text(encoding="utf-8").splitlines()
        config.write_text("\n".join(f"home = {old}" if line.startswith("home") else line
                                    for line in lines) + "\n", encoding="utf-8")
        python = python_of(env)
        if os.name != "nt":
            python.unlink()
            python.symlink_to(old / "python3")
        self.assertEqual(self.status(env)["status"], "Broken")
        repaired = self.tool("repair", env)
        self.assertEqual(repaired.returncode, 0, repaired.stderr)
        started = subprocess.run([str(python), "-I", "-c", "import sys; print(sys.base_prefix)"],
                                 capture_output=True, text=True, check=False)
        self.assertEqual(started.returncode, 0, started.stderr)
        self.assertEqual(Path(started.stdout.strip()).resolve(), BASE.resolve())
        self.assertEqual(self.status(env)["status"], "Ready")

    def test_pip_says_what_to_do_about_a_windows_long_path(self):
        # pip's own words when a file's path passes Windows' 260 characters. The tool keeps
        # them and adds the two remedies; another failure gets no such advice.
        from swmmvis import _envtool
        env = self.create()
        long_path = ("ERROR: Could not install packages due to an OSError: [Errno 2] No such file "
                     "or directory: 'C:\\Users\\caleb\\AppData\\...\\deep.pyi'\n"
                     "HINT: This error might have occurred since this system does not have "
                     "Windows Long Path support enabled. You can find information on how to "
                     "enable this at https://pip.pypa.io/warnings/enable-long-paths\n")
        other = "ERROR: No matching distribution found for demo_pkg\n"
        said = {}
        for name, message in (("long", long_path), ("other", other)):
            fake = self.folder / f"fake_pip_{name}.py"
            fake.write_text(f"import sys\nsys.stderr.write({message!r})\nsys.exit(1)\n",
                            encoding="utf-8")
            errors = io.StringIO()
            with mock.patch.object(_envtool, "PIP", ["-I", "-B", fake]), \
                    contextlib.redirect_stderr(errors):
                self.assertEqual(_envtool.pip(env, ["install", "demo_pkg"]), 1)
            said[name] = errors.getvalue()
        self.assertIn("enable-long-paths", said["long"])
        self.assertIn("shorter folder", said["long"])
        self.assertIn("turn long paths on", said["long"])
        self.assertIn(str(env), said["long"])
        self.assertEqual(said["other"], other)

    def test_clone_copies_user_packages(self):
        source = self.create("source")
        make_wheel(self.wheels, "demo_pkg", "1.0")
        self.install(source, "demo_pkg")
        clone = self.folder / "clone"
        result = self.tool("clone", source, clone, "--offline", "--find-links", self.wheels)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        probe = self.run_logged([python_of(clone), "-I", "-B", "-c",
                                 "import importlib.metadata as m; print(m.version('demo_pkg'))"])
        self.assertEqual(probe.stdout.strip(), "1.0", probe.stderr)
        self.assertEqual(self.status(clone)["status"], "Ready")

    def test_sync_satisfies_requirements(self):
        env = self.create()
        make_wheel(self.wheels, "demo_pkg", "1.0")
        requirements = self.folder / "requirements.txt"
        requirements.write_text("# a workspace's requirements\ndemo_pkg==1.0\n", encoding="utf-8")
        status = self.status(env, "--requirements", requirements)
        self.assertEqual(status["status"], "Needs sync")
        self.assertTrue(any("demo_pkg" in r for r in status["reasons"]), status)
        synced = self.tool("sync", env, requirements, "--offline", "--find-links", self.wheels)
        self.assertEqual(synced.returncode, 0, synced.stdout + synced.stderr)
        self.assertEqual(self.status(env, "--requirements", requirements)["status"], "Ready")

    def test_export_lists_user_packages_only(self):
        env = self.create()
        make_wheel(self.wheels, "demo_pkg", "1.0")
        self.install(env, "demo_pkg")
        lock = self.folder / "workspace" / "requirements.lock"
        result = self.tool("export", env, lock)
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = [line for line in lock.read_text(encoding="utf-8").splitlines()
                 if line and not line.startswith("#")]
        self.assertEqual(lines, ["demo_pkg==1.0"])

    def test_list_shows_user_packages(self):
        env = self.create()
        make_wheel(self.wheels, "demo_pkg", "1.0")
        self.install(env, "demo_pkg")
        result = self.tool("list", env)
        self.assertEqual(result.returncode, 0, result.stderr)
        names = {p["name"].lower().replace("-", "_") for p in json.loads(result.stdout)}
        self.assertIn("demo_pkg", names)
        self.assertNotIn("numpy", names)

    def test_uninstalling_a_protected_package_is_refused(self):
        env = self.create()
        result = self.tool("pip", env, "--", "uninstall", "-y", "numpy")
        self.assertEqual(result.returncode, 2)
        self.assertIn("protected", result.stderr)
        self.assertTrue(any(SITE.glob("numpy-*.dist-info")))

    def test_remove_deletes_only_environments(self):
        env = self.create()
        self.assertEqual(self.tool("remove", env).returncode, 0)
        self.assertFalse(env.exists())
        other = self.folder / "not-an-environment"
        other.mkdir()
        refused = self.tool("remove", other)
        self.assertEqual(refused.returncode, 2)
        self.assertTrue(other.exists())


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
