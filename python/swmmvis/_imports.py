# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Where a run's imports come from: the script's folder and its workspace, for that run only.

During a run, ``sys.path`` starts with the script's folder, then (for a script inside a package)
the folder holding the package, then the workspace's root folder. A script inside a package (each
folder from it upwards has ``__init__.py``, below the workspace's root) runs as that package's
module, as ``python -m pkg.script`` would, so its relative imports work. The earlier ``sys.path``
comes back when the run ends.

Modules from the workspace that an earlier run imported are dropped before each run, so an edited
module is read again. Modules of the Python runtime and its environments are never dropped, even
when the workspace's folder holds them.
"""
import contextlib
import json
import runpy
import site
import sys
import sysconfig
from pathlib import Path


def recorded_workspace(folder):
    """The workspace folder the run recorded in ``<folder>/run.json`` belongs to, or None."""
    try:
        record = json.loads((Path(folder) / "run.json").read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    workspace = record.get("workspace") if isinstance(record, dict) else None
    return Path(workspace) if workspace else None


def package_of(script, workspace=None):
    """``(module, base)``: the dotted name script runs as and the folder that name starts from;
    ``(None, script's folder)`` when its folder is not a package."""
    script = Path(script).resolve()
    stop = Path(workspace).resolve() if workspace else None
    parts = [script.stem]
    folder = script.parent
    while folder != stop and folder.parent != folder and (folder / "__init__.py").is_file():
        parts.insert(0, folder.name)
        folder = folder.parent
    if len(parts) == 1 or not all(part.isidentifier() for part in parts):
        return None, script.parent
    return ".".join(parts), folder


def _protected():
    """The runtime's folders and every installed-packages folder on ``sys.path`` (environments
    add theirs directly): modules there are never dropped."""
    folders = {sys.prefix, sys.base_prefix, sys.exec_prefix, *site.getsitepackages()}
    folders.update(sysconfig.get_paths().get(key, "") for key in ("stdlib", "purelib", "platlib"))
    folders.update(entry for entry in sys.path
                   if Path(entry).name in ("site-packages", "dist-packages"))
    return [Path(folder).resolve() for folder in folders if folder]


def forget(roots):
    """Drop the modules whose files are under any of roots (and not in the runtime's folders)."""
    roots = [Path(root).resolve() for root in roots if root]
    protected = _protected()
    for name, module in list(sys.modules.items()):
        files = [getattr(module, "__file__", None)]
        files += list(getattr(module, "__path__", None) or ())  # namespace packages
        for file in filter(None, files):
            try:
                path = Path(file).resolve()
            except (OSError, TypeError, ValueError):
                continue
            if any(path.is_relative_to(root) for root in roots) and not any(
                    path.is_relative_to(folder) for folder in protected):
                sys.modules.pop(name, None)
                break


@contextlib.contextmanager
def paths(script, workspace=None):
    """For the run of script: set ``sys.path`` up as the module says, after dropping the
    workspace's modules; yields the dotted name to run script as, or None to run it by path."""
    module, base = package_of(script, workspace)
    folders = [Path(script).resolve().parent, base]
    if workspace:
        folders.append(Path(workspace).resolve())
    forget(folders)
    saved = list(sys.path)
    entries = []
    for folder in map(str, folders):
        if folder not in entries:
            entries.append(folder)
    sys.path[:0] = entries
    try:
        yield module
    finally:
        sys.path[:] = saved


def run(script, workspace=None, run_name="__main__"):
    """Run script as run_name with its imports set up; returns its globals."""
    with paths(script, workspace) as module:
        if module:
            return runpy.run_module(module, run_name=run_name, alter_sys=True)
        return runpy.run_path(str(script), run_name=run_name)


def tool_imports(tool, workspace=None):
    """For the tool a run record names: yields the module name to load it by. A package's tool
    imports as installed; a workspace's tool file imports as a script does."""
    if tool.get("module"):
        return contextlib.nullcontext(tool["module"])
    return paths(tool["file"], workspace)
