# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Environments made from the base runtime: ``python3 -I -B -m swmmvis._envtool <command> ...``.

Run by the base interpreter. An environment is a ``venv`` that sees the base's packages
(``--system-site-packages``) and has no pip of its own. Its pip configuration (``pip.conf``, or
``pip.ini`` on Windows) pins the protected packages with ``constraints.txt`` beside the base and
looks for wheels in the plugin's ``wheels/`` folder, so pip cannot replace a protected package from
SWMMVis or from a terminal.

Commands: ``create``, ``status`` (JSON), ``repair``, ``clone``, ``remove``, ``list`` (JSON),
``pip`` (any pip command in the environment), ``sync`` (install a requirements file), ``export``
(write the environment's own packages as a lock file). ``--offline`` gives pip ``--no-index``, so
it installs from the wheel folder and ``--find-links`` only. Exit status: 0 done, 1 a command it
ran failed, 2 refused (the reason is on stderr).
"""
import argparse
import datetime
import json
import os
import re
import shutil
import subprocess
import sys
import sysconfig
import venv
from pathlib import Path

RUNTIME = Path(sys.base_prefix).parent
CONSTRAINTS = RUNTIME / "constraints.txt"
WHEELS = RUNTIME / "wheels"
CHECK = Path(__file__).with_name("_envcheck.py")
PIP = ["-I", "-B", "-m", "pip", "--disable-pip-version-check", "--no-input"]
# What pip and Windows print when a file's path passes Windows' 260 characters.
LONG_PATH_SIGNS = ("enable-long-paths", "[WinError 206]", "filename or extension is too long")


class Refused(Exception):
    """The tool will not do what was asked; the text says why."""


def normalize(name):
    return re.sub(r"[-_.]+", "-", name).lower()


def python_of(env):
    return Path(env) / ("Scripts/python.exe" if os.name == "nt" else "bin/python3")


def is_environment(env):
    return (Path(env) / "pyvenv.cfg").is_file()


def protected():
    """{normalized name: version} of the packages constraints.txt pins."""
    pins = {}
    for line in CONSTRAINTS.read_text(encoding="utf-8").splitlines():
        name, _, version = line.split("#", 1)[0].strip().partition("==")
        if version:
            pins[normalize(name)] = version.strip()
    return pins


def base_abi_tag():
    """The engine ABI tag of the base's openswmm, read from its marker as text."""
    path = Path(sysconfig.get_paths()["purelib"]) / "openswmm" / "_external_engine.py"
    match = re.search(r"ENGINE_ABI_TAG\s*=\s*['\"]([^'\"]+)['\"]",
                      path.read_text(encoding="utf-8")) if path.is_file() else None
    return match.group(1) if match else None


def write_config(env):
    # pip splits both values on spaces and has no quoting for them. A file URI carries a folder
    # such as "Program Files" as %20.
    name = "pip.ini" if os.name == "nt" else "pip.conf"
    (Path(env) / name).write_text(
        "# Written by SWMMVis Automation: the base's protected packages stay as they are.\n"
        f"[global]\nfind-links = {WHEELS.as_uri()}\n\n"
        f"[install]\nconstraint = {CONSTRAINTS.as_uri()}\n",
        encoding="utf-8")


def builder(upgrade=False):
    return venv.EnvBuilder(system_site_packages=True, with_pip=False, upgrade=upgrade,
                           symlinks=os.name != "nt")


def run(command):
    """Run command with its output passed through; return 0, or 1 when it failed."""
    sys.stdout.flush()
    return 0 if subprocess.call([str(c) for c in command]) == 0 else 1


def capture(command):
    result = subprocess.run([str(c) for c in command], capture_output=True, text=True,
                            check=False)
    if result.returncode != 0:
        raise Refused(f"{' '.join(str(c) for c in command)} failed: {result.stderr.strip()}")
    return result.stdout


def require_environment(env):
    if not is_environment(env):
        raise Refused(f"{env} is not an environment: it has no pyvenv.cfg")


def create(env):
    env = Path(env)
    if env.exists() and any(env.iterdir()):
        raise Refused(f"{env} exists and is not empty")
    builder().create(env)
    write_config(env)
    print(f"Created {env} from {sys.base_prefix} (Python {sys.version.split()[0]})")
    return 0


def repair(env):
    require_environment(env)
    if os.name != "nt":
        # venv's upgrade leaves an existing link alone, so a link to another Python (a SWMMVis
        # that has moved, or another copy of it) would stay. Remove them; venv makes them again.
        for link in (Path(env) / "bin").glob("python*"):
            if link.is_symlink():
                link.unlink()
    builder(upgrade=True).create(env)
    write_config(env)
    print(f"Repaired {env}: it uses {sys.base_prefix} and pins the protected packages again")
    return 0


def status(env, requirements=None):
    """The environment's status and the reasons for it, as a dictionary."""
    env = Path(env)
    if not is_environment(env):
        return {"status": "Broken", "reasons": [f"{env} has no pyvenv.cfg"]}
    config = {key.strip(): value.strip() for key, _, value in
              (line.partition("=") for line in
               (env / "pyvenv.cfg").read_text(encoding="utf-8").splitlines())}
    home = Path(config.get("home", ""))
    expected = Path(sys.executable).resolve().parent
    if not home.is_dir() or home.resolve() != expected:
        return {"status": "Broken",
                "reasons": [(f"it was made from {home}, not from this SWMMVis's Python "
                             f"({expected}); repair it")]}
    pins = protected()
    try:
        checked = subprocess.run([str(python_of(env)), "-I", "-S", "-B", str(CHECK), str(env),
                                  *pins],
                                 capture_output=True, text=True, timeout=120, check=False)
        report = json.loads(checked.stdout) if checked.returncode == 0 else None
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        checked, report = None, None
        detail = str(error)
    else:
        detail = checked.stderr.strip()[-2000:]
    if report is None:
        return {"status": "Broken", "reasons": [f"its Python does not start: {detail}"]}
    if Path(report["basePrefix"]).resolve() != Path(sys.base_prefix).resolve():
        # pyvenv.cfg names this base, but the interpreter the environment starts is another's.
        return {"status": "Broken",
                "reasons": [(f"it runs the Python of {report['basePrefix']}, not this "
                             f"SWMMVis's ({sys.base_prefix}); repair it")]}
    reasons = []
    for name, (dist, version, folder) in report["environment"].items():
        if name in pins:
            reasons.append(f"{dist} {version} in {folder} shadows the protected {dist} "
                           f"{pins[name]}")
    if not reasons:
        reasons += [f"{module} shadows a protected package" for module in
                    report["shadowingModules"]]
    reasons += [f"{name} in this environment replaces the one SWMMVis ships, which runs on "
                f"SWMMVis's own Qt" if name in ("PySide6", "shiboken6") else
                f"{name} is importable: SWMMVis's Qt cannot be shared with another Qt binding"
                for name in report["foreignQt"]]
    tag = base_abi_tag()
    if report["openswmmAbiTag"] != tag:
        reasons.append(f"openswmm is built for engine ABI {report['openswmmAbiTag']}, "
                       f"not {tag}")
    result = {"status": "Incompatible" if reasons else "Ready", "reasons": reasons,
              "python": report["version"], "check": report}
    if not reasons and requirements:
        installed = {**{k: v[1] for k, v in report["base"].items()},
                     **{k: v[1] for k, v in report["environment"].items()}}
        unmet = unmet_requirements(requirements, installed)
        if unmet:
            result.update(status="Needs sync", reasons=unmet)
    return result


def unmet_requirements(path, installed):
    """Requirement lines of path that installed ({normalized name: version}) does not satisfy.

    Option lines (``-r``, ``-e``, ``--index-url``, ...) are not evaluated.
    """
    from pip._vendor.packaging.requirements import InvalidRequirement, Requirement

    unmet = []
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if not line or line.startswith("-"):
            continue
        try:
            requirement = Requirement(line)
        except InvalidRequirement as error:
            unmet.append(f"{line}: {error}")
            continue
        if requirement.marker is not None and not requirement.marker.evaluate():
            continue
        version = installed.get(normalize(requirement.name))
        if version is None:
            unmet.append(f"{line} is not satisfied: {requirement.name} is not installed")
        elif not requirement.specifier.contains(version, prereleases=True):
            unmet.append(f"{line} is not satisfied: {requirement.name} {version} is installed")
    return unmet


def pip(env, arguments, offline=False):
    require_environment(env)
    arguments = list(arguments)
    if arguments and arguments[0] == "uninstall":
        pins = protected()
        for name in arguments[1:]:
            if not name.startswith("-") and normalize(name) in pins:
                raise Refused(f"{name} is protected: it belongs to SWMMVis's Python and cannot be "
                              "uninstalled from an environment")
    if offline and arguments and arguments[0] in ("install", "download", "wheel"):
        arguments.insert(1, "--no-index")
    # pip's errors pass through as they come; a Windows long-path failure also gets the remedies.
    sys.stdout.flush()
    process = subprocess.Popen([str(c) for c in (python_of(env), *PIP, *arguments)],
                               stderr=subprocess.PIPE, text=True, errors="replace")
    long_path = False
    for line in process.stderr:
        sys.stderr.write(line)
        sys.stderr.flush()
        long_path = long_path or any(sign in line for sign in LONG_PATH_SIGNS)
    if process.wait() == 0:
        return 0
    if long_path:
        print("A file of this package has a path longer than 260 characters, where Windows "
              "stops while long paths are turned off. Make the environment in a shorter folder "
              f"(this one is {env}), or turn long paths on in Windows and start SWMMVis again.",
              file=sys.stderr)
    return 1


def freeze(env):
    return capture([python_of(env), *PIP, "freeze", "--local", "--exclude-editable"])


def links(find_links):
    return ["--find-links", find_links] if find_links else []


def clone(source, env, offline=False, find_links=None):
    require_environment(source)
    packages = freeze(source)
    create(env)
    requirements = Path(env) / ".swmmvis" / "clone-requirements.txt"
    requirements.parent.mkdir(parents=True, exist_ok=True)
    requirements.write_text(f"# Packages of {source}\n{packages}", encoding="utf-8")
    if not packages.strip():
        return 0
    return pip(env, ["install", "-r", requirements, *links(find_links)], offline)


def sync(env, requirements, offline=False, find_links=None):
    return pip(env, ["install", "-r", requirements, *links(find_links)], offline)


def export(env, output):
    require_environment(env)
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    stamp = datetime.datetime.now().astimezone().isoformat(timespec="seconds")
    output.write_text(f"# Packages of {env}, exported by SWMMVis Automation {stamp}\n"
                      f"{freeze(env)}", encoding="utf-8")
    print(f"Wrote {output}")
    return 0


def remove(env):
    require_environment(env)
    shutil.rmtree(env)
    print(f"Removed {env}")
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(prog="python -m swmmvis._envtool")
    commands = parser.add_subparsers(dest="command", required=True)
    for name in ("create", "repair", "remove", "list"):
        commands.add_parser(name).add_argument("env")
    command = commands.add_parser("status")
    command.add_argument("env")
    command.add_argument("--requirements")
    command = commands.add_parser("clone")
    command.add_argument("source")
    command.add_argument("env")
    command.add_argument("--offline", action="store_true")
    command.add_argument("--find-links")
    command = commands.add_parser("sync")
    command.add_argument("env")
    command.add_argument("requirements")
    command.add_argument("--offline", action="store_true")
    command.add_argument("--find-links")
    command = commands.add_parser("export")
    command.add_argument("env")
    command.add_argument("output")
    command = commands.add_parser("pip")
    command.add_argument("env")
    command.add_argument("--offline", action="store_true")
    command.add_argument("arguments", nargs="*", help="pip's arguments, after --")
    args = parser.parse_args(argv)
    try:
        if args.command == "create":
            return create(args.env)
        if args.command == "repair":
            return repair(args.env)
        if args.command == "remove":
            return remove(args.env)
        if args.command == "list":
            require_environment(args.env)
            return run([python_of(args.env), *PIP, "list", "--local", "--format", "json"])
        if args.command == "status":
            print(json.dumps(status(args.env, args.requirements)))
            return 0
        if args.command == "clone":
            return clone(args.source, args.env, args.offline, args.find_links)
        if args.command == "sync":
            return sync(args.env, args.requirements, args.offline, args.find_links)
        if args.command == "export":
            return export(args.env, args.output)
        arguments = args.arguments[1:] if args.arguments[:1] == ["--"] else args.arguments
        return pip(args.env, arguments, args.offline)
    except Refused as error:
        print(error, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
