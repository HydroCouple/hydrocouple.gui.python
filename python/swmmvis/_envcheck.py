# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Report what an environment's interpreter sees, without importing any package.

``swmmvis._envtool status`` runs this file as ``<env python> -I -S -B _envcheck.py <env>
<names...>``, where the names are the protected distributions. ``-S`` skips ``site``, so no
``.pth`` file and no package code runs, and ``sys.prefix`` stays the base's (``site`` is what
switches it to the environment); the script adds the environment's and the base's site-packages
itself, reads
dist-info folders and the openswmm marker as text, and prints one JSON object. Standard library
only.
"""
import importlib.util
import json
import re
import site
import sys
from pathlib import Path

FOREIGN_QT = ("PyQt5", "PyQt6", "PySide2", "PySide6")


def normalize(name):
    return re.sub(r"[-_.]+", "-", name).lower()


def distributions(folders):
    """{normalized name: [name, version, folder]} of the dist-info folders; the first one wins."""
    found = {}
    for folder in folders:
        for info in sorted(Path(folder).glob("*.dist-info")):
            name, _, version = info.name[: -len(".dist-info")].partition("-")
            found.setdefault(normalize(name), [name, version, str(folder)])
    return found


def main():
    folder = sys.argv[1]
    protected = {normalize(name) for name in sys.argv[2:]}
    environment_sites = [p for p in site.getsitepackages([folder]) if Path(p).is_dir()]
    base_sites = site.getsitepackages([sys.base_prefix])
    sys.path.extend(environment_sites + base_sites)
    environment = distributions(environment_sites)
    # Import names of protected packages present in the environment's own site-packages.
    modules = []
    for folder in environment_sites:
        for entry in Path(folder).iterdir():
            stem = entry.name[:-3] if entry.suffix == ".py" else entry.name
            if normalize(stem) in protected and not entry.name.endswith(".dist-info"):
                modules.append(str(entry))
    tag = None
    spec = importlib.util.find_spec("openswmm")
    if spec and spec.submodule_search_locations:
        marker = Path(list(spec.submodule_search_locations)[0]) / "_external_engine.py"
        if marker.is_file():
            match = re.search(r"ENGINE_ABI_TAG\s*=\s*['\"]([^'\"]+)['\"]",
                              marker.read_text(encoding="utf-8"))
            tag = match.group(1) if match else None
    print(json.dumps({
        "environmentFolder": folder,
        "environmentSites": environment_sites,
        "basePrefix": sys.base_prefix,
        "version": sys.version.split()[0],
        "environment": environment,
        "base": distributions(base_sites),
        "shadowingModules": modules,
        "foreignQt": [name for name in FOREIGN_QT if importlib.util.find_spec(name)],
        "openswmmAbiTag": tag,
    }))


if __name__ == "__main__":
    main()
